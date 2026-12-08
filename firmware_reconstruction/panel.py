"""Host bindings for the C panel controller and settings store."""

import ctypes
from enum import IntEnum
import functools
import hashlib
import os
from pathlib import Path
import tempfile

from tools.build_c import BUILD, ROOT, build


class Mode(IntEnum):
    T, A, C, F = range(4)


class Key(IntEnum):
    MODE, MENU, WAVE, ZERO, PRINT, ENTER, CANCEL, UP, DOWN, LEFT, RIGHT = range(11)


class Screen(IntEnum):
    (LIVE, WAVELENGTH, SERVICE, C_MENU, STANDARD_COUNT, STANDARD, C_LOAD, C_DELETE,
     C_CONFIRM, CURVE, F_MENU, COEFFICIENT, RESULTS, RESULTS_MENU) = range(14)


class Status(IntEnum):
    (READY, ZEROED, DARK_RECORDED, REFERENCE_REQUIRED, ARGUMENT_ERROR, CURVE_ERROR,
     NO_CURVE, MEMORY_FULL, SAVED, DELETED, WRONG_WAVELENGTH, INVALID_MEASUREMENT,
     RESULT_ADDED, EXPORT_RESULTS, DEVICE_ERROR) = range(15)


class View(ctypes.Structure):
    _fields_ = [
        *((field, ctypes.c_int) for field in (
            "mode", "screen", "menu_index", "status", "wavelength_tenths", "adc", "valid",
            "standard_index", "standard_count", "curve_count", "selected_curve", "active_curve", "result_count",
        )),
        *((field, ctypes.c_double) for field in (
            "value", "absorbance", "transmittance", "edit", "slope", "intercept", "correlation",
        )),
    ]


class Result(ctypes.Structure):
    _fields_ = [("mode", ctypes.c_int), ("wavelength_tenths", ctypes.c_int), ("value", ctypes.c_double)]


class Point(ctypes.Structure):
    _fields_ = [("absorbance", ctypes.c_double), ("concentration", ctypes.c_double)]


SETTINGS_CAPACITY = 32768


@functools.lru_cache(maxsize=1)
def _library():
    source = ROOT / "firmware_reconstruction"
    inputs = [source / "pe5400_panel.c", source / "pe5400_twin.c"]
    digest = hashlib.sha256(os.environ.get("CC", "").encode())
    for file in [*inputs, source / "pe5400_panel.h", source / "pe5400_twin.h", ROOT / "tools/build_c.py"]:
        digest.update(hashlib.sha256(file.read_bytes()).digest())
    filename = "pe5400_panel.dll" if os.name == "nt" else "libpe5400_panel.so"
    binary = BUILD / "panel" / digest.hexdigest()[:16] / filename
    if not binary.is_file():
        build(binary, inputs, shared=True, math=True)
    lib = ctypes.CDLL(str(binary))
    pointer = ctypes.c_void_p
    integer = ctypes.c_int
    signature = {
        "create": (pointer, []),
        "destroy": (None, [pointer]),
        "press": (integer, [pointer, integer]),
        "mode": (integer, [pointer, integer]),
        "adc": (integer, [pointer, integer]),
        "number": (integer, [pointer, ctypes.c_double]),
        "get_view": (None, [pointer, ctypes.POINTER(View)]),
        "result": (integer, [pointer, integer, ctypes.POINTER(Result)]),
        "curve": (integer, [pointer, integer, ctypes.POINTER(Point), integer]),
        "command": (ctypes.c_size_t, [pointer, ctypes.c_char_p, ctypes.c_char_p, ctypes.c_size_t]),
        "take_uart": (ctypes.c_size_t, [pointer, ctypes.c_char_p, ctypes.c_size_t]),
        "export": (ctypes.c_size_t, [pointer, ctypes.c_char_p, ctypes.c_size_t]),
        "restore": (integer, [pointer, ctypes.c_char_p]),
    }
    for name, (restype, argtypes) in signature.items():
        method = getattr(lib, f"pe_panel_{name}")
        method.restype = restype
        method.argtypes = argtypes
    return lib


class Panel:
    def __init__(self, settings: Path | None = None):
        self.lib = _library()
        self.state = self.lib.pe_panel_create()
        if not self.state:
            raise MemoryError("Cannot create PE-5400UV panel")
        try:
            if settings is not None and settings.is_file():
                self.load(settings)
        except (OSError, ValueError):
            self.close()
            raise

    def __enter__(self):
        return self

    def __exit__(self, *_):
        self.close()

    def close(self):
        if self.state:
            self.lib.pe_panel_destroy(self.state)
            self.state = None

    def press(self, key):
        if not self.lib.pe_panel_press(self.state, key):
            raise ValueError("Unknown keypad key")

    def select_mode(self, mode):
        if not self.lib.pe_panel_mode(self.state, mode):
            raise ValueError("Unknown measurement mode")

    def adc(self, count):
        if not 0 <= count <= 65535 or not self.lib.pe_panel_adc(self.state, count):
            raise ValueError("ADC count must be between 0 and 65535")

    def set_number(self, number):
        if not self.lib.pe_panel_number(self.state, number):
            raise ValueError("Value out of range for this entry")

    def view(self):
        snapshot = View()
        self.lib.pe_panel_get_view(self.state, snapshot)
        return snapshot

    def records(self):
        for index in range(self.view().result_count):
            record = Result()
            if self.lib.pe_panel_result(self.state, index, record):
                yield record

    def curve_points(self, slot):
        points = (Point * 9)()
        length = self.lib.pe_panel_curve(self.state, slot, points, len(points))
        return [(point.absorbance, point.concentration) for point in points[:length]]

    def command(self, line):
        reply = ctypes.create_string_buffer(384)
        size = self.lib.pe_panel_command(self.state, line, reply, len(reply))
        return reply.raw[:size]

    def take_uart(self):
        event = ctypes.create_string_buffer(128)
        size = self.lib.pe_panel_take_uart(self.state, event, len(event))
        return event.raw[:size]

    def export(self):
        text = ctypes.create_string_buffer(SETTINGS_CAPACITY)
        size = self.lib.pe_panel_export(self.state, text, len(text))
        if not size:
            raise ValueError("Cannot serialize panel settings")
        return text.raw[:size]

    def save(self, path):
        data = self.export()
        path.parent.mkdir(parents=True, exist_ok=True)
        staging = None
        try:
            with tempfile.NamedTemporaryFile(dir=path.parent, prefix=path.name + ".", delete=False) as temporary:
                staging = Path(temporary.name)
                temporary.write(data)
                temporary.flush()
                os.fsync(temporary.fileno())
            os.replace(staging, path)
        finally:
            if staging is not None:
                staging.unlink(missing_ok=True)

    def load(self, path):
        with path.open("rb") as file:
            self.restore(file.read(SETTINGS_CAPACITY))

    def restore(self, data):
        if (len(data) >= SETTINGS_CAPACITY or b"\x00" in data
                or not self.lib.pe_panel_restore(self.state, data)):
            raise ValueError("Invalid PE-5400UV settings file")
