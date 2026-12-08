"""Read live firmware LCD frames from a private Renode process."""

import base64
from contextlib import suppress
from dataclasses import dataclass
import json
from queue import Empty, Queue
import subprocess
from tempfile import TemporaryDirectory
from threading import Thread
from time import monotonic

from emulator.run_renode import ROOT, private_config, renode_console
from tools.render_lcd import HEIGHT, WIDTH


@dataclass(frozen=True)
class Frame:
    pixels: bytes
    ready: bool
    mode: int
    uart: bytes


class LcdSession:
    def __init__(self):
        command, env = renode_console()
        self.directory = TemporaryDirectory(prefix="pe5400-lcd-")
        self.lines = Queue()
        try:
            self.process = subprocess.Popen(
                command + private_config(self.directory.name), cwd=ROOT, env=env,
                stdin=subprocess.PIPE, stdout=subprocess.PIPE, stderr=subprocess.STDOUT,
                encoding="utf-8", errors="replace",
            )
        except OSError:
            self.directory.cleanup()
            raise
        self.reader = Thread(target=self._read_output, daemon=True)
        self.reader.start()
        try:
            self._command("include @emulator/pe5400.resc; pe_board 3")
        except (OSError, RuntimeError):
            self.close()
            raise

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def _read_output(self):
        try:
            for line in self.process.stdout:
                self.lines.put(line.strip())
        finally:
            self.lines.put(None)

    def _command(self, command, timeout=30):
        marker = "PE5400_LCD_STEP_DONE"
        self.process.stdin.write(f'{command}\necho "{marker}"\n')
        self.process.stdin.flush()
        deadline = monotonic() + timeout
        lines = []
        while True:
            try:
                line = self.lines.get(timeout=max(0, deadline - monotonic()))
            except Empty as exc:
                raise RuntimeError("Renode timed out.\n" + "\n".join(lines[-8:])) from exc
            if line == marker:
                break
            if line is None:
                raise RuntimeError("Renode closed.\n" + "\n".join(lines[-30:]))
            lines.append(line)
        errors = ("There was an error executing command", "Errors during compilation", "Fatal error",
                  "MCS51 execution stopped", "Could not tokenize")
        if any(error in line for error in errors for line in lines):
            raise RuntimeError("\n".join(lines[-12:]))
        return lines

    def _sample(self, command=""):
        lines = self._command(f"{command}; pe_lcd_sample" if command else "pe_lcd_sample")
        prefix = "PE5400_LCD "
        records = [line[len(prefix):] for line in lines if line.startswith(prefix)]
        if len(records) != 1:
            raise RuntimeError("Renode did not return one LCD frame.")
        record = json.loads(records[0])
        pixels = base64.b64decode(record["pixels"], validate=True)
        if len(pixels) != WIDTH * HEIGHT // 8:
            raise RuntimeError("Unexpected framebuffer size.")
        return Frame(pixels, record["ready"], record["mode"], bytes.fromhex(record["uart"]))

    def tick(self):
        return self._sample('emulation RunFor "0.2"')

    def boot(self):
        return self._sample("pe_boot")

    def reset(self):
        return self._sample('machine Reset; pe_board 3; emulation RunFor "0.2"')

    def key(self, row, bit):
        if type(row) is not int or type(bit) is not int or not 0 <= row <= 3 or not 4 <= bit <= 7:
            raise ValueError("Invalid keypad coordinates.")
        return self._sample(f'pe_key "{row}" "{bit}" "0.35" "0.5"')

    def adc(self, value):
        if type(value) is not int or not 0 <= value <= 65535:
            raise ValueError("ADC input must be an integer between 0 and 65535.")
        return self._sample(f'pe_adc "{value}"; emulation RunFor "1"')

    def uart(self, command):
        if not 1 <= len(command) <= 29 or any(not 32 <= ord(char) <= 126 for char in command):
            raise ValueError("Use 1 to 29 printable ASCII characters.")
        return self._sample(f'pe_lcd_uart "{command.encode("ascii").hex()}"')

    def close(self):
        try:
            if self.process.poll() is None:
                try:
                    self.process.stdin.write("quit\n")
                    self.process.stdin.flush()
                    self.process.wait(timeout=3)
                except (OSError, subprocess.TimeoutExpired):
                    self.process.kill()
                    self.process.wait(timeout=3)
        finally:
            self.reader.join(timeout=2)
            with suppress(OSError):
                self.process.stdin.close()
            self.process.stdout.close()
            self.directory.cleanup()
