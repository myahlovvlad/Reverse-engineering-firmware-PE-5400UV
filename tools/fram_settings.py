"""Read or edit verified PE-5400UV 3.17.0 settings in a raw 32 KiB F-RAM image."""

import argparse
import json
import math
from pathlib import Path
import struct

SIZE = 32768
MODES = "TACF"
MODE = 0x3459
MODE_VALID = 0x345E
WAVELENGTH = 0x534E
WAVELENGTH_VALID = 0x5352
CURVES = 0x0971
CURVE_COUNT = 0x1AD3
CURVE_RECORD = struct.Struct(">22fB")
MAX_STANDARDS = 9


def read_settings(image):
    if len(image) != SIZE:
        raise ValueError("The F-RAM image must be exactly 32768 bytes.")
    if image[MODE_VALID] != 0x55 or image[WAVELENGTH_VALID] != 0x55:
        raise ValueError("The original firmware's mode or wavelength validation marker is missing.")
    mode = image[MODE]
    wavelength, = struct.unpack_from(">f", image, WAVELENGTH)
    if mode >= len(MODES) or not 190.0 <= wavelength <= 1000.0:
        raise ValueError("Stored mode or wavelength is outside the PE-5400UV range.")
    return MODES[mode], wavelength


def update_mode(image, mode):
    read_settings(image)
    if len(mode) != 1 or mode not in MODES:
        raise ValueError("Mode must be T, A, C or F.")
    edited = bytearray(image)
    edited[MODE] = MODES.index(mode)
    return bytes(edited)


def read_curves(image):
    if len(image) != SIZE:
        raise ValueError("The F-RAM image must be exactly 32768 bytes.")
    count = image[CURVE_COUNT]
    if count > (CURVE_COUNT - CURVES) // CURVE_RECORD.size:
        raise ValueError("Invalid number of calibrations in the F-RAM image.")
    curves = []
    for slot in range(count):
        record = CURVE_RECORD.unpack_from(image, CURVES + slot * CURVE_RECORD.size)
        wavelength, slope, intercept, correlation, standards = record[2 * MAX_STANDARDS:]
        if not 2 <= standards <= MAX_STANDARDS:
            raise ValueError(f"Invalid standard count in calibration {slot + 1}.")
        absorbance = record[:standards]
        concentration = record[MAX_STANDARDS:MAX_STANDARDS + standards]
        if not all(math.isfinite(v) for v in (*absorbance, *concentration, wavelength, slope,
                                             intercept, correlation)):
            raise ValueError(f"Non-finite value in calibration {slot + 1}.")
        curves.append({
            "wavelength_nm": wavelength,
            "slope": slope,
            "intercept": intercept,
            "correlation": correlation,
            "points": [{"absorbance": a, "concentration": c} for a, c in zip(absorbance, concentration)],
        })
    return curves


def to_panel_settings(image):
    from firmware_reconstruction.panel import Panel

    mode, wavelength = read_settings(image)
    curves = read_curves(image)
    with Panel() as panel:
        header, defaults = panel.export().decode("ascii").splitlines()
        fields = defaults.split()
        fields[0:2] = [str(MODES.index(mode)), str(round(wavelength * 10))]
        lines = [header, " ".join(fields)]
        for slot, curve in enumerate(curves):
            points = curve["points"]
            values = [str(slot), str(round(curve["wavelength_nm"] * 10)), str(len(points))]
            for point in points:
                values.extend(format(point[field], ".17g") for field in ("absorbance", "concentration"))
            lines.append(" ".join(values))
        panel.restore(("\n".join(lines) + "\n").encode("ascii"))
        return panel.export()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("image", type=Path)
    parser.add_argument("--mode", choices=list(MODES))
    parser.add_argument("--curves", action="store_true", help="Print settings and calibrations as JSON")
    destination = parser.add_mutually_exclusive_group()
    destination.add_argument("--output", type=Path, help="New file for edited F-RAM settings")
    destination.add_argument("--panel-settings", type=Path, help="Export settings for the editable C panel")
    args = parser.parse_args()
    if bool(args.output) != (args.mode is not None):
        parser.error("Use --output together with --mode.")
    try:
        image = args.image.read_bytes()
        if args.output:
            image = update_mode(image, args.mode)
        mode, wavelength = read_settings(image)
        if args.curves:
            curves = read_curves(image)
        path = args.output or args.panel_settings
        if path:
            contents = to_panel_settings(image) if args.panel_settings else image
            with path.open("xb") as output:
                output.write(contents)
    except (OSError, ValueError) as error:
        parser.exit(1, f"{error}\n")
    if args.curves:
        print(json.dumps({"mode": mode, "wavelength_nm": wavelength, "curves": curves}, indent=2))
    else:
        print(f"mode={mode} wavelength_nm={wavelength:.1f}")


if __name__ == "__main__":
    main()
