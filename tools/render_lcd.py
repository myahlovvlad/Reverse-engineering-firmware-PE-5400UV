"""Render a 1024-byte PE-5400UV LCD snapshot as a grayscale PNG."""

import argparse
from pathlib import Path
import struct
import zlib


WIDTH = 128
HEIGHT = 64


def chunk(kind, data):
    content = kind + data
    return struct.pack(">I", len(data)) + content + struct.pack(">I", zlib.crc32(content))


def render(frame, scale=4):
    if len(frame) != WIDTH * HEIGHT // 8:
        raise ValueError("Expected 1024 bytes in LCD page order")
    if not 1 <= scale <= 32:
        raise ValueError("Scale must be in 1..32")
    scanlines = []
    for y in range(HEIGHT):
        row = bytearray([0])  # PNG filter type.
        for x in range(WIDTH):
            pixel = 0 if frame[(y // 8) * WIDTH + x] & (1 << (y % 8)) else 255
            row.extend(bytes([pixel]) * scale)
        scanlines.append(bytes(row) * scale)
    header = struct.pack(">IIBBBBB", WIDTH * scale, HEIGHT * scale, 8, 0, 0, 0, 0)
    return (b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", header)
            + chunk(b"IDAT", zlib.compress(b"".join(scanlines))) + chunk(b"IEND", b""))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--scale", type=int, default=4)
    args = parser.parse_args()
    args.output.write_bytes(render(args.input.read_bytes(), args.scale))


if __name__ == "__main__":
    main()
