# Executed by Renode's IronPython monitor.
import json
import os
import re
from collections import deque
from System import Convert


_uart = deque(maxlen=65536)


def _core():
    return monitor.Machine["sysbus.mcs51"]


def _collect_uart(value):
    _uart.append(chr(value))


def _read_uart():
    data = "".join(_uart)
    _uart.clear()
    return data


def _run_for(seconds):
    duration = float(seconds)
    if not 0 < duration <= 120:
        raise ValueError("Use a duration in (0, 120] seconds")
    monitor.Parse('emulation RunFor "%s"' % duration)


def _send(line):
    if not 1 <= len(line) <= 29 or any(not 32 <= ord(c) <= 126 for c in line):
        raise ValueError("Use 1 to 29 printable ASCII characters")
    core = _core()
    for character in line + "\r":
        core.WriteChar(ord(character))


def mc_pe_read():
    print(repr(_read_uart()))


def mc_pe_uart(line, duration="1"):
    _send(line)
    _run_for(duration)
    mc_pe_read()


def _press(row, column, hold, settle):
    core = _core()
    core.SetKey(int(row), int(column), True)
    try:
        _run_for(hold)
    finally:
        core.SetKey(int(row), int(column), False)
    _run_for(settle)


def mc_pe_key(row="1", column="6", hold="1.5", settle="6.5"):
    _press(row, column, hold, settle)


def _save_frame(filename):
    data = "".join(chr(value) for value in _core().ReadFramebuffer())
    with open(filename, "wb") as output:
        output.write(data)
    return data


def mc_pe_lcd(filename="lcd.bin"):
    frame = _save_frame(filename)
    print("LCD XDATA 0x385F: %d bytes, %d set pixels" %
          (len(frame), sum(bin(ord(value)).count("1") for value in frame)))


def mc_pe_fram_save(filename="fram.bin"):
    path = os.path.join(os.environ["PE5400_BUILD_DIR"], filename)
    try:
        _core().SaveFram(path)
    except Exception as error:
        print("F-RAM save failed: %s" % error)
        return
    print("F-RAM saved: %s" % path)


def mc_pe_fram_load(filename="fram.bin"):
    path = os.path.join(os.environ["PE5400_BUILD_DIR"], filename)
    try:
        _core().LoadFram(path)
    except Exception as error:
        print("F-RAM load failed: %s" % error)
        return
    print("F-RAM loaded: %s" % path)


def mc_pe_lcd_sample():
    core = _core()
    print("PE5400_LCD " + json.dumps({
        "pixels": Convert.ToBase64String(core.ReadFramebuffer()),
        "mode": core.ReadXdata(0x3459),
        "ready": core.Hits(0x5501) != 0,
        "uart": _read_uart().encode("hex"),
    }))


def mc_pe_lcd_uart(wire):
    _send(wire.decode("hex"))
    _run_for(6)


def _verify_hits(core, addresses):
    for address in addresses:
        if core.Hits(address) == 0:
            raise Exception("Execution did not reach 0x%04X" % address)


def _enter_main(board=False, trace_directory=None):
    core = _core()
    for index in range(25 if board else 14):
        if core.Hits(0x5501):
            break
        trace = {0: "startup_home_trace.csv", 4: "wavelength_home_trace.csv"}.get(index) if trace_directory else None
        if trace:
            core.StartBoardCapture()
        _press(1, 6, 2 if board else 1.5, 6 if board else 6.5)
        if trace:
            core.SaveBoardCapture(os.path.join(trace_directory, trace))
    _run_for(30)
    _verify_hits(core, (0x41f0, 0x4305, 0x93d6, 0x9e61, 0x5501, 0x5540, 0x5630))


def mc_pe_boot():
    _run_for(10)
    _enter_main(_core().BoardValue(10) == 3)
    print(_core().State())


def mc_pe_board(profile=None):
    core = _core()
    if profile is not None:
        core.SetBoardProfile(int(profile))
    print(json.dumps(_board_state(core), sort_keys=True))


def mc_pe_adc(sample):
    _core().SetAdcSample(int(sample))


def mc_pe_fault(mask):
    _core().SetBoardFaults(int(mask))


def _board_state(core):
    names = ("filter_position", "secondary_position", "wavelength_position", "adc_conversions",
             "filter_steps", "secondary_steps", "wavelength_steps", "adc_last_sample",
             "adc_clock", "adc_setup", "profile", "fault_mask")
    return {name: core.BoardValue(index) for index, name in enumerate(names)}


def mc_pe_verify():
    core = _core()
    output_dir = os.environ["PE5400_BUILD_DIR"]
    _run_for(1)
    startup = _read_uart()
    if "PE-5400UV Version:3.17.0\r\n" not in startup:
        raise Exception("Expected startup UART bytes are missing")
    _verify_hits(core, (0x0000, 0x8e4d, 0x8e94, 0x9e0e, 0xae49, 0x8893))
    _save_frame(os.path.join(output_dir, "lcd_logo.bin"))
    _run_for(9)
    _save_frame(os.path.join(output_dir, "lcd_diagnostics.bin"))
    _enter_main()
    _save_frame(os.path.join(output_dir, "lcd_main.bin"))
    _read_uart()

    exchanges = []
    for command, answer in (
        ("connect", "ok.\r\n>"),
        ("gettype", "PE-5400UV\r\n>"),
        ("getsoftver", "3.17.0\r\n>"),
        ("gethardver", "R0B\r\n>"),
        ("company", "Ecros Group\r\n>"),
        ("getwl", "Error\r\n>"),
        ("help", None),
        ("cap", None),
        ("quit", "\r\n>"),
    ):
        if command == "cap":
            frame = _save_frame(os.path.join(output_dir, "lcd_before_cap.bin"))
        _send(command)
        _run_for(6)
        received = _read_uart()
        if answer is not None and received != command + "\r\n" + answer:
            raise Exception("Unexpected UART bytes for %s: %r" % (command, received))
        if command == "help" and not ("Command List:" in received and "getsoftver" in received):
            raise Exception("Native help output is missing")
        if command == "cap":
            payload = re.findall(r"0X([0-9A-F]{2}),", received)
            lcd = "".join(chr(int(value, 16)) for value in payload)
            with open(os.path.join(output_dir, "lcd_cap.bin"), "wb") as capture:
                capture.write(lcd[6:])
            if lcd[:6] != "\x22\x01\x80\x00\x40\x00" or lcd[6:] != frame:
                raise Exception("LCD UART capture does not match XDATA (%d payload bytes)" % len(lcd))
        exchanges.append({"command": command, "tx": received})

    _verify_hits(core, (0x88a4, 0x5765, 0x4de5))
    state = core.State()
    if not state.endswith("exception=0 uart_overruns=0"):
        raise Exception(state)
    with open(os.path.join(output_dir, "uart.log"), "wb") as uart:
        uart.write(startup + "".join(exchange["tx"] for exchange in exchanges))
    with open(os.path.join(output_dir, "exchanges.json"), "w") as recording:
        json.dump({"startup": startup, "state": state, "exchanges": exchanges}, recording, indent=2)
        recording.write("\n")
    core.Export(os.path.join(output_dir, "executed_addresses.txt"), 0)
    core.Export(os.path.join(output_dir, "xdata.csv"), 1)
    core.Export(os.path.join(output_dir, "io_events.csv"), 2)
    print(state)
    print("PE5400_VERIFY_OK")


def mc_pe_verify_board():
    core = _core()
    core.SetBoardProfile(3)
    directory = os.environ["PE5400_BUILD_DIR"]
    _run_for(10)
    _enter_main(board=True, trace_directory=directory)
    before = _board_state(core)
    _read_uart()
    exchanges = []

    def exchange(command, answer, duration=6):
        _send(command)
        _run_for(duration)
        reply = _read_uart()
        if reply != command + "\r\n" + answer:
            raise Exception("Unexpected %s response: %r" % (command, reply))
        exchanges.append({"command": command, "tx": reply})

    exchange("connect", "ok.\r\n>")
    exchange("getwl", " 546.0\r\n>")
    exchange("ga", "8\r\n\r\n>")
    exchange("ge", "Bad Argument\r\n>")
    exchange("ge 1", "16000\r\n\r\n>")
    exchange("getdark", "16000\r\n" * 8 + "\r\n>")
    core.SetAdcSample(32123)
    conversions = core.BoardValue(3)
    core.StartBoardCapture()
    exchange("ge 1", "32123\r\n\r\n>")
    core.SaveBoardCapture(os.path.join(directory, "adc_trace.csv"))
    if core.BoardValue(3) <= conversions or core.BoardValue(7) != 32123:
        raise Exception("The physical ADC pins did not deliver the second sample")
    wavelength_steps = core.BoardValue(6)
    core.StartBoardCapture()
    exchange("swl 540", "\r\n>", 10)
    core.SaveBoardCapture(os.path.join(directory, "wavelength_trace.csv"))
    wavelength_delta = core.BoardValue(6) - wavelength_steps
    if wavelength_delta <= 0:
        raise Exception("The wavelength drive did not step")
    exchange("getwl", " 540.0\r\n>")
    exchange("sa 3", "\r\n>")
    exchange("ga", "3\r\n\r\n>")
    filter_steps = core.BoardValue(4)
    core.StartBoardCapture()
    exchange("setfilter 2", "\r\n>", 15)
    core.SaveBoardCapture(os.path.join(directory, "filter_trace.csv"))
    filter_delta = core.BoardValue(4) - filter_steps
    if filter_delta <= 0:
        raise Exception("The filter wheel did not step")
    exchange("quit", "\r\n>")
    after = _board_state(core)
    if (after["wavelength_steps"] <= before["wavelength_steps"]
            or after["filter_steps"] <= before["filter_steps"]
            or after["adc_conversions"] <= before["adc_conversions"]
            or after["adc_last_sample"] != 32123):
        raise Exception("Missing board activity: %r -> %r" % (before, after))
    state = core.State()
    if not state.endswith("exception=0 uart_overruns=0"):
        raise Exception(state)
    evidence = {"before": before, "after": after, "state": state, "exchanges": exchanges,
                "command_steps": {"swl 540": wavelength_delta, "setfilter 2": filter_delta}}
    _save_frame(os.path.join(directory, "lcd_board_540.bin"))
    with open(os.path.join(directory, "board_exchanges.json"), "w") as output:
        json.dump(evidence, output, indent=2, sort_keys=True)
        output.write("\n")
    print(state)
    print("PE5400_BOARD_VERIFY_OK")


def mc_pe_verify_panel():
    core = _core()
    core.SetBoardProfile(3)
    _run_for(10)
    _enter_main(board=True)
    directory = os.environ["PE5400_BUILD_DIR"]
    sequence = []
    for index, (mode, expected) in enumerate((("A", 1), ("C", 2), ("F", 3), ("T", 0), ("A", 1))):
        if index:
            _press(3, 6, 1.5, 0.5)
        actual = core.ReadXdata(0x3459)
        if expected != actual:
            raise Exception("Expected mode %s (%d), got %d" % (mode, expected, actual))
        filename = "mode_%d_%s.bin" % (index, mode)
        _save_frame(os.path.join(directory, filename))
        sequence.append({"mode": mode, "xdata_3459": actual, "frame": filename})
    output = {"key": {"row": 3, "bit": 6}, "sequence": sequence, "state": core.State()}
    with open(os.path.join(directory, "panel_sequence.json"), "w") as recording:
        json.dump(output, recording, indent=2)
        recording.write("\n")
    print("PE5400_PANEL_VERIFY_OK")


def mc_pe_verify_bsp():
    core = _core()
    core.SetBoardProfile(1)
    core.SetAdcSample(32123)
    _run_for(0.05)
    if _read_uart() != "PE5400 W78 BSP\r\n":
        raise Exception("The W78 probe did not boot")

    for command, expected in (("a", "ADC=7D7B\r\n"), ("m", "FRAM[0000]=00\r\n")):
        _send(command)
        _run_for(1)
        answer = _read_uart()
        if answer != expected:
            raise Exception("Unexpected W78 reply to %r: %r" % (command, answer))

    fixture = bytearray(32768)
    fixture[0x3459] = 1
    fixture[0x345e] = fixture[0x5352] = 0x55
    fixture[0x534e:0x5352] = bytearray([0x44, 0x05, 0x40, 0x00])
    path = os.path.join(os.environ["PE5400_BUILD_DIR"], "w78e516", "probe_fram.bin")
    with open(path, "wb") as output:
        output.write(bytes(fixture))
    core.LoadFram(path)
    _send("s")
    _run_for(1)
    settings = _read_uart()
    if settings != "MODE=A WL=44054000\r\n":
        raise Exception("The W78 probe did not decode the original settings fields: %r" % settings)

    for command, answer in (("connect", "ok."), ("gettype", "PE-5400UV"),
                            ("getwl", " 533.0"), ("ge 1", "32123\r\n")):
        _send(command)
        _run_for(1)
        expected = command + "\r\n" + answer + "\r\n>"
        if _read_uart() != expected:
            raise Exception("Missing compatible W78 CLI response to %r" % command)

    core.SetBoardFaults(1)
    _send("a")
    _run_for(1)
    if _read_uart() != "ADC timeout\r\n":
        raise Exception("The W78 probe did not time out when DRDY stayed high")
    _send("ud")
    _run_for(0.1)
    if _read_uart() != "ud\r\n" or core.ReadSfr(0xbf) != 3 or (core.ReadSfr(0x87) & 1) == 0:
        raise Exception("The W78 probe did not request entry to LDROM")
    print(core.State())
    print("PE5400_BSP_VERIFY_OK")


_core().CharReceived += _collect_uart
