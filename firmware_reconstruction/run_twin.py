"""Build and run the portable PE-5400UV C functional twin."""

import argparse
import os
import subprocess
import sys

from firmware_reconstruction.serial_port import enter_update, exchange, list_ports, open_port, run_terminal
from tools.build_c import BUILD, ROOT, build


def build_twin():
    sources = ROOT / "firmware_reconstruction"
    name = "pe5400_twin.exe" if os.name == "nt" else "pe5400_twin"
    return build(BUILD / "twin" / name, [sources / "pe5400_twin.c", sources / "twin_console.c"], math=True)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--command", action="append", metavar="LINE")
    connection = parser.add_mutually_exclusive_group()
    connection.add_argument("--port", help="Operate the real instrument over a COM port")
    connection.add_argument("--ports", action="store_true", help="List available serial ports")
    parser.add_argument("--timeout", type=float, default=30, help="Seconds to wait for a batch UART reply")
    parser.add_argument("--enter-update", action="store_true", help="Send the original service command ud")
    args = parser.parse_args()
    if args.enter_update and (not args.port or args.command):
        parser.error("--enter-update requires --port and cannot be used with --command.")
    if not 0 < args.timeout < float("inf"):
        parser.error("--timeout must be positive and finite.")
    try:
        if args.ports:
            for port in list_ports():
                print(f"{port.device}  {port.description}")
            return
        if args.port:
            with open_port(args.port) as port:
                if args.enter_update:
                    enter_update(port, sys.stdout.buffer, args.timeout)
                elif args.command:
                    for line in args.command:
                        exchange(port, line, sys.stdout.buffer, args.timeout)
                else:
                    run_terminal(port, sys.stdin, sys.stdout.buffer, sys.stderr)
            return
    except (OSError, RuntimeError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    except KeyboardInterrupt:
        return
    binary = build_twin()
    if args.command:
        program = ("\n".join(args.command) + "\n").encode("ascii")
        result = subprocess.run([str(binary)], input=program, stdout=subprocess.PIPE, check=True)
        sys.stdout.buffer.write(result.stdout)
    else:
        subprocess.run([str(binary)], check=True)


if __name__ == "__main__":
    main()
