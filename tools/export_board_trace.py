"""Decode Renode board samples and export VCD for waveform viewers."""

import argparse
from collections import Counter
import csv
from dataclasses import dataclass
import json
from pathlib import Path


MODEL_HZ = 1843200
PHASES = (1, 3, 2, 6, 4, 12, 8, 9)


@dataclass(frozen=True)
class Event:
    cycle: int
    kind: str
    address: int
    value: int


def read_trace(path):
    events = []
    with path.open(encoding="ascii", newline="") as source:
        for row in csv.DictReader(source):
            event = Event(int(row["cycle"]), row["kind"], int(row["address"], 16), int(row["value"], 16))
            if (events and event.cycle < events[-1].cycle
                    or (event.kind, event.address) not in {("A", 0x90), ("M", 0x8000), ("M", 0x8002), ("H", 0x8001)}
                    or not 0 <= event.value <= 255):
                raise ValueError(f"Invalid event at cycle {event.cycle}")
            events.append(event)
    if not events:
        raise ValueError("No board events")
    return events


def adc_transactions(events):
    previous = None
    command = None
    bits = 0
    value = 0
    transactions = []
    widths = (8, 8, 8, 16, 8, 8, 24, 24)
    for event in events:
        if event.kind != "A":
            continue
        pins = event.value
        rising_selected = previous is not None and not previous & 1 and pins & 1 and not pins & 2
        previous = pins
        if not rising_selected:
            continue
        if command is None:
            bit = (pins >> 4) & 1
            if not bits and bit:
                continue
            value = (value << 1) | bit
            bits += 1
            if bits == 8:
                command = value
                bits = value = 0
        else:
            read = bool(command & 8)
            bit = (pins >> (3 if read else 4)) & 1
            value = (value << 1) | bit
            bits += 1
            if bits == widths[(command >> 4) & 7]:
                transactions.append({"command": f"{command:02X}", "read": read, "value": value})
                command = None
                bits = value = 0
    return transactions


def summary(events):
    axes = (("filter", 0x8000, 0), ("secondary", 0x8000, 4), ("wavelength", 0x8002, 4))
    phase_changes = {}
    for name, address, shift in axes:
        previous = None
        steps = 0
        for event in events:
            if event.kind != "M" or event.address != address:
                continue
            nibble = (event.value >> shift) & 15
            if nibble not in PHASES:
                continue
            phase = PHASES.index(nibble)
            if previous is not None and (phase - previous) % 8 in {1, 7}:
                steps += 1
            previous = phase
        phase_changes[name] = steps
    return {"events": dict(Counter(event.kind for event in events)),
            "adc": adc_transactions(events), "steps": phase_changes}


def vcd(events):
    lines = ["$timescale 1ns $end", "$scope module PE5400_Renode $end"]
    channels = {
        ("A", 0x90): (("sclk", "a"), ("cs_n", "b"), ("drdy_n", "c"), ("dout", "d"), ("din", "e")),
        ("H", 0x8001): ((None, None), ("filter_index", "f"), ("secondary_home_n", "g"), ("wavelength_home_n", "h")),
    }
    for names in channels.values():
        for name, symbol in names:
            if symbol is not None:
                lines.append(f"$var wire 1 {symbol} {name} $end")
    motors = {0x8000: ("i", "coils_8000"), 0x8002: ("j", "coils_8002_high")}
    for symbol, name in motors.values():
        lines.append(f"$var wire 8 {symbol} {name} $end")
    lines.extend(("$upscope $end", "$enddefinitions $end"))
    begin = events[0].cycle
    previous = None
    for event in events:
        stamp = (event.cycle - begin) * 1_000_000_000 // MODEL_HZ
        if stamp != previous:
            lines.append(f"#{stamp}")
            previous = stamp
        if event.kind == "M":
            lines.append(f"b{event.value:08b} {motors[event.address][0]}")
        else:
            for bit, (_, symbol) in enumerate(channels[event.kind, event.address]):
                if symbol is not None:
                    lines.append(f"{(event.value >> bit) & 1}{symbol}")
    return "\n".join(lines) + "\n"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("trace", type=Path)
    parser.add_argument("--vcd", type=Path)
    args = parser.parse_args()
    events = read_trace(args.trace)
    if args.vcd:
        args.vcd.write_text(vcd(events), encoding="ascii")
    print(json.dumps(summary(events), indent=2))


if __name__ == "__main__":
    main()
