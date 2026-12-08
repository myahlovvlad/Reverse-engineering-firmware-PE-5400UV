import json
from pathlib import Path
import subprocess
import unittest

from firmware_reconstruction.run_twin import build_twin


ROOT = Path(__file__).resolve().parents[1]


class TwinTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.binary = build_twin()

    def run_commands(self, *commands):
        return subprocess.run(
            [str(self.binary)], input=("\n".join(commands) + "\n").encode("ascii"),
            capture_output=True, check=True,
        ).stdout

    def test_reference_session_matches_original_uart(self):
        recording = ROOT / "analysis" / "renode" / "board_exchanges.json"
        original = json.loads(recording.read_text(encoding="utf-8"))["exchanges"]
        commands = [exchange["command"] for exchange in original]
        commands.insert(commands.index("ge 1", commands.index("getdark")), ":adc 32123")
        self.assertEqual(self.run_commands(*commands), "".join(item["tx"] for item in original).encode("ascii"))

    def test_photometry_uses_dark_and_blank_at_current_gain(self):
        response = self.run_commands(
            "connect", "sa 1", ":adc 100", ":dark", ":adc 30100", "rezero", ":adc 15100", ":measure",
        )
        self.assertIn(b"rezero\r\n30100\r\n1\r\n\r\n>50.000 %T, 0.301030 A\r\n", response)

    def test_wrong_gain_and_wavelength_leave_state_unchanged(self):
        response = self.run_commands("connect", "sa 0", "ga", "swl 1001", "getwl")
        self.assertIn(b"sa 0\r\nBad Argument\r\n>ga\r\n8\r\n\r\n>", response)
        self.assertIn(b"swl 1001\r\nBad Argument\r\n>getwl\r\n 546.0\r\n>", response)

    def test_virtual_filter_and_wavelength_fault_do_not_commit(self):
        response = self.run_commands("connect", ":fault 10", "swl 540", "setfilter 2", "getwl", ":state")
        self.assertIn(b"swl 540\r\nError\r\n>setfilter 2\r\nError\r\n>getwl\r\n 546.0", response)
        self.assertIn(b'"wavelength_nm":546.0,"filter":0', response)

    def test_original_identity_and_lamp_protocol(self):
        original = json.loads((ROOT / "analysis/renode/exchanges.json").read_text(encoding="utf-8"))
        expected = [entry for entry in original["exchanges"] if entry["command"] not in {"getwl", "cap", "quit"}]
        self.assertEqual(
            self.run_commands(*(entry["command"] for entry in expected)),
            "".join(entry["tx"] for entry in expected).encode("ascii"),
        )
        response = self.run_commands("connect", "wuoff", "getwu", "wuon", "getwu", "setlamp 0", "setlamp 2")
        self.assertEqual(response, b"connect\r\nok.\r\n>wuoff\r\n\r\n>getwu\r\n0\r\n>"
                         b"wuon\r\n\r\n>getwu\r\n1\r\n>setlamp 0\r\nBad Argument\r\n>setlamp 2\r\n\r\n>")

    def test_console_accepts_uart_cr_and_ignores_crlf_tail(self):
        result = subprocess.run(
            [str(self.binary)], input=b"connect\rgettype\r\ngetsoftver\rquit\r",
            capture_output=True, check=True,
        )
        self.assertEqual(result.stdout, b"connect\r\nok.\r\n>gettype\r\nPE-5400UV\r\n>"
                         b"getsoftver\r\n3.17.0\r\n>quit\r\n\r\n>")
