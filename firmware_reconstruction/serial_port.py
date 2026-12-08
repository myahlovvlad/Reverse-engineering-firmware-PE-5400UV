"""UART transport for the PE-5400UV terminal and virtual panel."""

from queue import Empty, Queue
from threading import Thread
from time import monotonic


MAX_COMMAND = 29
PROMPT = b"\r\n>"
BAD_ARGUMENT = b"Bad Argument\r\n>"


def open_port(name, *, timeout=0.05):
    try:
        import serial
    except ImportError as error:
        raise RuntimeError("Install pyserial to use a COM port.") from error
    return serial.serial_for_url(name, baudrate=115200, bytesize=serial.EIGHTBITS,
                                parity=serial.PARITY_NONE, stopbits=serial.STOPBITS_ONE,
                                timeout=timeout, write_timeout=0.5)


def list_ports():
    try:
        from serial.tools.list_ports import comports
    except ImportError as error:
        raise RuntimeError("Install pyserial to list COM ports.") from error
    return comports()


class CommandLines:
    def __init__(self):
        self.buffer = bytearray()
        self.invalid = False

    def feed(self, data):
        for byte in data:
            if byte in (13, 10):
                line = None if self.invalid else bytes(self.buffer)
                self.buffer.clear()
                self.invalid = False
                if line != b"":
                    yield line
            elif self.invalid:
                continue
            elif not 32 <= byte <= 126 or len(self.buffer) == MAX_COMMAND:
                self.invalid = True
            else:
                self.buffer.append(byte)


def command_bytes(line):
    data = line.encode("ascii")
    if not 1 <= len(data) <= MAX_COMMAND or any(not 32 <= byte <= 126 for byte in data):
        raise ValueError(f"Use 1–{MAX_COMMAND} printable ASCII characters.")
    return data


def write_bytes(port, data):
    if port.write(data) != len(data):
        raise OSError("Incomplete write to the COM port.")


def exchange(port, line, output, timeout, *, terminator=PROMPT):
    write_bytes(port, command_bytes(line) + b"\r")
    deadline = monotonic() + timeout
    reply = bytearray()
    while monotonic() < deadline:
        chunk = port.read(max(1, min(4096, port.in_waiting)))
        if chunk:
            output.write(chunk)
            output.flush()
            reply.extend(chunk)
            if terminator in reply:
                return bytes(reply)
    raise TimeoutError(f"No complete UART reply to {line!r}.")


def enter_update(port, output, timeout):
    reply = exchange(port, "connect", output, timeout)
    if b"connect\r\nok.\r\n>" not in reply:
        raise ValueError("The instrument did not acknowledge connect.")
    reply = exchange(port, "gettype", output, timeout)
    if b"gettype\r\nPE-5400UV\r\n>" not in reply:
        raise ValueError("The connected device did not identify itself as PE-5400UV.")
    exchange(port, "ud", output, timeout, terminator=b"ud\r\n")


def run_terminal(port, source, output, errors):
    lines = Queue()

    def collect():
        for line in source:
            lines.put(line.rstrip("\r\n"))
        lines.put(None)

    Thread(target=collect, daemon=True).start()
    while True:
        received = port.read(max(1, min(4096, port.in_waiting)))
        if received:
            output.write(received)
            output.flush()
        try:
            line = lines.get_nowait()
        except Empty:
            continue
        if line is None:
            return
        if line:
            try:
                write_bytes(port, command_bytes(line) + b"\r")
            except ValueError as error:
                print(error, file=errors)
