"""Build the W78E516DDG board probe as Intel HEX and a raw APROM image."""

import argparse
from pathlib import Path
import shutil
import subprocess

from tools.build_c import BUILD, ROOT


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--sdcc", default="sdcc", help="SDCC executable for the current host")
    args = parser.parse_args()
    executable = shutil.which(args.sdcc)
    if executable is None:
        parser.error("SDCC was not found. Install SDCC or pass --sdcc.")
    sdcc = Path(executable).resolve()
    bin_name = "makebin.exe" if sdcc.suffix.lower() == ".exe" else "makebin"
    makebin = sdcc.with_name(bin_name)
    if not makebin.is_file():
        parser.error(f"{bin_name} was not found next to SDCC")

    source = ROOT / "firmware_reconstruction" / "w78e516"
    output = BUILD / "w78e516"
    output.mkdir(parents=True, exist_ok=True)
    flags = ["-mmcs51", "--model-small", "--iram-size", "256", "--code-size", "65536"]
    modules = ("probe", "board", "settings")
    for name in modules:
        subprocess.run([str(sdcc), *flags, "-c", str(source / f"{name}.c")], cwd=output, check=True)
    subprocess.run([str(sdcc), *flags, *(f"{name}.rel" for name in modules), "-o", "pe5400_bsp.ihx"],
                   cwd=output, check=True)
    subprocess.run([str(makebin), "-p", "-s", "65536", "pe5400_bsp.ihx", "pe5400_bsp.bin"],
                   cwd=output, check=True)
    print(output / "pe5400_bsp.bin")


if __name__ == "__main__":
    main()
