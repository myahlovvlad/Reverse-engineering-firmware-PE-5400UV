"""Export and assemble a lossless PE-5400UV A51 source listing."""

import argparse
import csv
from dataclasses import dataclass
import hashlib
import json
from pathlib import Path
import re

from emulator.run_renode import BUILD, IMAGE, ROOT, SHA256, check_image


LISTING = ROOT / "analysis" / "disassembly"
SOURCE = ROOT / "firmware_reconstruction" / "product_uv_5400_ru.a51"
REBUILT = BUILD / "PRODUCT_UV_5400_RU.rebuilt.bin"


@dataclass(frozen=True)
class Instruction:
    raw: bytes
    listing: str


def read_instructions(image):
    instructions = {}
    next_address = 0
    with (LISTING / "instructions.csv").open(encoding="utf-8", newline="") as source:
        for row in csv.DictReader(source):
            address = int(row["address"], 16)
            raw = bytes.fromhex(row["bytes"])
            if (not 1 <= len(raw) <= 3 or address < next_address
                    or image[address:address + len(raw)] != raw):
                raise ValueError(f"Invalid disassembly bytes or address at {address:04X}")
            instructions[address] = Instruction(raw, row["listing"])
            next_address = address + len(raw)
    return instructions


def export_source(image, instructions, destination):
    destination.parent.mkdir(parents=True, exist_ok=True)
    with destination.open("w", encoding="ascii", newline="\n") as target:
        target.write(
            "; PE-5400UV 3.17.0 APROM. MCS-51 CODE starts at 0000h.\n"
            "; DB preserves the original encoding. Instruction mnemonics are comments.\n"
            "; Ranges absent from the disassembly are preserved verbatim.\n"
            "        ORG 0000H\n"
        )

        def emit(address, raw, note=""):
            operands = ",".join(f"0{value:02X}H" for value in raw)
            target.write(f"        DB {operands:<79} ; {address:04X} {note}\n")

        address = 0
        for start, instruction in instructions.items():
            while address < start:
                length = min(16, start - address)
                emit(address, image[address:address + length])
                address += length
            emit(start, instruction.raw, instruction.listing)
            address += len(instruction.raw)
        while address < len(image):
            emit(address, image[address:address + 16])
            address += 16
        target.write("        END\n")


def assemble(source):
    """Assemble the deliberately small ORG/DB/END subset used by the export."""
    image = bytearray()
    origin_seen = False
    end_seen = False
    for number, line in enumerate(source.read_text(encoding="ascii").splitlines(), 1):
        statement, _, comment = line.partition(";")
        statement = statement.strip()
        if not statement:
            continue
        if not end_seen and statement == "ORG 0000H" and not origin_seen:
            origin_seen = True
        elif origin_seen and not end_seen and statement == "END":
            end_seen = True
        elif origin_seen and not end_seen and statement.startswith("DB "):
            address = comment.split()[0] if comment.split() else ""
            operands = statement[3:].split(",")
            if (address != f"{len(image):04X}" or
                    not all(re.fullmatch(r"0[0-9A-F]{2}H", value) for value in operands)):
                raise ValueError(f"{source}:{number}: invalid DB bytes or address")
            image.extend(int(value[1:3], 16) for value in operands)
        else:
            raise ValueError(f"{source}:{number}: unsupported statement {statement!r}")
    if not end_seen or not image:
        raise ValueError(f"{source}: missing END or image bytes")
    return bytes(image)


def export_cli_table(image):
    with (LISTING / "cli_commands.csv").open("w", encoding="ascii", newline="") as output:
        table = csv.writer(output, lineterminator="\n")
        table.writerow(("table_address", "string_address", "command_id", "command"))
        for address in range(0xF5B0, 0xF62C, 4):
            space, high, low, code = image[address:address + 4]
            string_address = high * 256 + low
            if space != 0xFF or not 0xF43F <= string_address < 0xF510:
                raise ValueError(f"Invalid CLI table entry at {address:04X}")
            terminator = image.index(0, string_address, 0xF511)
            command = image[string_address:terminator].decode("ascii")
            table.writerow((f"{address:04X}", f"{string_address:04X}", f"{code:02X}", command))


def export_lcd_strings(image):
    # Запись содержит служебный байт, текст с завершающим нулём и добивку нулями.
    start, end, size = 0xE53B, 0xF03F, 47
    rows = []
    for address in range(start, end, size):
        record = image[address:address + size]
        encoded, terminator, padding = record[1:].partition(b"\x00")
        if not terminator or any(padding):
            raise ValueError(f"Invalid LCD string record at {address:04X}")
        rows.append((f"{address:04X}", f"{address + 1:04X}", f"{record[0]:02X}",
                     len(encoded), encoded.decode("euc_jp")))
    with (LISTING / "lcd_strings.csv").open("w", encoding="utf-8-sig", newline="") as output:
        table = csv.writer(output, lineterminator="\n")
        table.writerow(("record_address", "text_address", "prefix", "encoded_length", "text"))
        table.writerows(rows)


def export_coverage(image, instructions):
    starts = instructions.keys()
    instruction_bytes = {address + relative for address, insn in instructions.items()
                         for relative in range(len(insn.raw))}
    entries = BUILD / "executed_addresses.txt"
    executed = set(int(line, 16) for line in entries.read_text(encoding="ascii").splitlines()) if entries.exists() else set()
    missing_starts = sorted(executed - starts)
    if missing_starts:
        raise ValueError(f"Runtime addresses missing from listing: {', '.join(f'{a:04X}' for a in missing_starts[:24])}")
    result = {
        "sha256": hashlib.sha256(image).hexdigest(),
        "image_bytes": len(image),
        "static_instructions": len(instructions),
        "static_instruction_bytes": len(instruction_bytes),
        "other_bytes": len(image) - len(instruction_bytes),
        "executed_instruction_starts": len(executed) if entries.exists() else None,
        "byte_identical_rebuild": True,
    }
    (LISTING / "verification.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--export", action="store_true", help="Generate A51 and analysis indexes from image and Ghidra")
    parser.add_argument("--output", type=Path, default=REBUILT)
    parser.add_argument("--verify", action="store_true", help="Require the rebuilt image to match the original SHA-256")
    args = parser.parse_args()
    if args.export:
        check_image()
        image = IMAGE.read_bytes()
        instructions = read_instructions(image)
        export_source(image, instructions, SOURCE)
        export_cli_table(image)
        export_lcd_strings(image)
    rebuilt = assemble(SOURCE)
    digest = hashlib.sha256(rebuilt).hexdigest()
    if (args.verify or args.export) and digest != SHA256:
        raise SystemExit(f"Rebuilt image has unexpected SHA-256: {digest}")
    if args.export:
        export_coverage(image, instructions)
    args.output.parent.mkdir(parents=True, exist_ok=True)
    if args.output.resolve() == IMAGE or args.output.resolve() == SOURCE:
        raise SystemExit("Choose a separate path for the rebuilt image")
    args.output.write_bytes(rebuilt)
    print(f"{args.output}: {len(rebuilt)} bytes, SHA-256 {digest}")


if __name__ == "__main__":
    main()
