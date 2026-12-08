"""Build the MCS-51 core and run the original PE-5400UV image in Renode."""

import argparse
import hashlib
import os
import shutil
import subprocess
import tempfile
from pathlib import Path

from tools.build_c import BUILD, ROOT, build

IMAGE = ROOT / "src_firmware" / "PRODUCT_UV_5400_RU.bin"
SHA256 = "90c38def685ccedc075e59ff1dfbe182e054623f4dd69d117baed6152ceef6c5"


def check_image():
    if hashlib.sha256(IMAGE.read_bytes()).hexdigest() != SHA256:
        raise SystemExit("Unexpected PE-5400UV 3.17.0 image SHA-256")


def build_core():
    source = ROOT / "emulator" / "native"
    vendor = ROOT / "emulator" / "vendor" / "emu8051"
    name = "pe5400_mcs51.dll" if os.name == "nt" else "libpe5400_mcs51.so"
    inputs = [source / "pe5400.c", source / "board_model.c",
              *(vendor / name for name in ("core.c", "opcodes.c", "disasm.c"))]
    digest = hashlib.sha256(os.environ.get("CC", "").encode())
    for path in [*inputs, source / "board_model.h", vendor / "emu8051.h", ROOT / "tools" / "build_c.py"]:
        digest.update(hashlib.sha256(path.read_bytes()).digest())
    library = BUILD / "mcs51" / digest.hexdigest()[:16] / name
    if library.is_file():
        return library
    return build(library, inputs, [vendor], shared=True)


def renode_console():
    check_image()
    renode = shutil.which("Renode.exe" if os.name == "nt" else "renode")
    if not renode:
        raise SystemExit("Renode must be available on PATH")
    library = build_core()
    env = os.environ.copy()
    search = "PATH" if os.name == "nt" else "LD_LIBRARY_PATH"
    env[search] = os.pathsep.join(filter(None, (str(library.parent), env.get(search))))
    env["PE5400_BUILD_DIR"] = str(BUILD)
    return [renode, "--disable-gui", "--console", "--plain"], env


def private_config(directory):
    path = Path(directory) / "renode.ini"
    path.write_text(f"[general]\nhistory-path = {path.with_name('history')}\n", encoding="utf-8")
    return ["--config", str(path)]


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--verify", action="store_true", help="Run startup and UART checks")
    mode.add_argument("--verify-board", action="store_true", help="Verify ADC, filter and wavelength motion")
    mode.add_argument("--verify-panel", action="store_true", help="Record the original firmware keypad mode cycle")
    mode.add_argument("--verify-bsp", action="store_true", help="Run the compiled W78E516DDG board probe")
    mode.add_argument("--lcd", action="store_true", help="Open the live 128x64 LCD and controls")
    args = parser.parse_args()
    if args.lcd:
        from emulator.lcd_app import main as show_lcd

        show_lcd()
        return
    command, env = renode_console()
    verification = args.verify or args.verify_board or args.verify_panel or args.verify_bsp
    suffix = next((name for flag, name in ((args.verify_board, "_board"), (args.verify_panel, "_panel"),
                                           (args.verify_bsp, "_bsp")) if flag), "")
    if args.verify_bsp and not (BUILD / "w78e516" / "pe5400_bsp.bin").is_file():
        parser.error("Build the board probe with python -m tools.build_w78 first.")
    script = f"emulator/verify{suffix}.resc" if verification else "emulator/pe5400.resc"
    execute = f"include @{script}"
    if verification:
        execute += "; quit"
    command += ["--execute", execute]
    if verification:
        with tempfile.TemporaryDirectory(prefix="pe5400-verify-") as directory:
            result = subprocess.run(command + private_config(directory), cwd=ROOT, env=env,
                                    capture_output=True, timeout=120)
        log = result.stdout + result.stderr
        log_file = BUILD / f"renode{suffix}.log"
        log_file.write_bytes(log)
        lines = log.decode("utf-8", errors="replace").splitlines()
        marker = f"PE5400{suffix.upper()}_VERIFY_OK"
        if result.returncode or marker not in lines:
            print("\n".join(lines[-24:]))
            raise SystemExit(f"Renode verification failed; see {log_file}")
        for line in lines:
            if line.startswith(("Renode, version", "PC=0x", marker)):
                print(line)
    else:
        subprocess.run(command, cwd=ROOT, env=env, check=True)
    check_image()


if __name__ == "__main__":
    main()
