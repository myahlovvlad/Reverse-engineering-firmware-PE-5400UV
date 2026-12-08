from pathlib import Path
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

from firmware_reconstruction.panel import Key, Mode, Panel, Screen


class PanelTests(unittest.TestCase):
    def setUp(self):
        self.panel = Panel()
        self.addCleanup(self.panel.close)
        self.panel.adc(100)
        self.panel.press(Key.MENU)
        self.panel.press(Key.ENTER)
        self.panel.adc(30100)
        self.panel.press(Key.ZERO)

    def test_t_and_a_modes_zero_and_record(self):
        self.panel.adc(15100)
        self.assertEqual(self.panel.view().mode, Mode.A)
        self.assertAlmostEqual(self.panel.view().value, 0.30103, places=5)
        self.panel.select_mode(Mode.T)
        self.assertAlmostEqual(self.panel.view().value, 50)
        self.panel.press(Key.ENTER)
        self.assertEqual(self.panel.view().screen, Screen.RESULTS)
        self.panel.press(Key.ENTER)
        self.assertAlmostEqual(next(self.panel.records()).value, 50)

    def test_photometry_enter_emits_only_a_saved_measurement(self):
        self.panel.adc(15100)
        self.panel.press(Key.ENTER)
        self.assertEqual(self.panel.take_uart(), b"")
        self.panel.press(Key.ENTER)
        self.assertEqual(self.panel.take_uart(), b"WL= 546.0    T=  50.0    A= 0.301\r\n")
        self.assertEqual(self.panel.take_uart(), b"")
        self.panel.adc(100)
        self.panel.press(Key.ENTER)
        self.assertEqual(self.panel.take_uart(), b"")

    def test_quantitative_enter_matches_the_original_uart_record(self):
        self.panel.restore(
            b"PE5400-PANEL-1\n2 5460 8 0 1 1 0 1 0\n"
            b"0 5460 2 0.4001242220401764 2 0.22281816601753235 1\n"
        )
        self.panel.press(Key.ZERO)
        self.panel.adc(15100)
        self.panel.press(Key.DOWN)
        for _ in range(3):
            self.panel.press(Key.ENTER)
            self.assertEqual(self.panel.take_uart(), b"")
        self.panel.press(Key.ENTER)
        self.assertEqual(self.panel.take_uart(),
                         b"WL= 546.0    T=  50.0    A=  0.301    K= 5.640    B=-0.257    C= 1.441\r\n")

    def test_cli_controls_the_same_device_as_the_panel(self):
        self.assertEqual(self.panel.command(b"connect"), b"connect\r\nok.\r\n>")
        self.assertEqual(self.panel.command(b"swl 540"), b"swl 540\r\n\r\n>")
        self.assertEqual(self.panel.view().wavelength_tenths, 5400)

    def test_c_calibrate_measure_delete_and_restart(self):
        self.panel.select_mode(Mode.C)
        self.panel.press(Key.ENTER)
        self.panel.press(Key.ENTER)
        self.assertEqual(self.panel.view().screen, Screen.STANDARD)
        for adc, concentration in ((15100, 4), (7600, 7)):
            self.panel.adc(adc)
            self.panel.set_number(concentration)
            self.panel.press(Key.ENTER)
        view = self.panel.view()
        self.assertEqual(view.screen, Screen.CURVE)
        self.assertAlmostEqual(view.correlation, 1)
        self.assertAlmostEqual(view.value, 7)
        with TemporaryDirectory() as directory:
            path = Path(directory) / "settings.txt"
            self.panel.save(path)
            with Panel(path) as recovered:
                self.assertEqual(recovered.view().mode, Mode.C)
                self.assertEqual(recovered.view().curve_count, 1)
                self.assertEqual(recovered.curve_points(0), self.panel.curve_points(0))
                self.assertFalse(recovered.view().valid)
                recovered.press(Key.DOWN)
                recovered.press(Key.DOWN)
                recovered.press(Key.ENTER)
                recovered.press(Key.ENTER)
                recovered.press(Key.ENTER)
                self.assertEqual(recovered.view().curve_count, 0)

    def test_f_coefficients_edit_cancel_and_restore(self):
        self.panel.select_mode(Mode.F)
        self.panel.press(Key.ENTER)
        self.panel.set_number(4)
        self.panel.press(Key.ENTER)
        self.panel.press(Key.DOWN)
        self.panel.press(Key.ENTER)
        self.panel.set_number(1.5)
        self.panel.press(Key.ENTER)
        self.panel.press(Key.ENTER)
        self.panel.set_number(99)
        self.panel.press(Key.CANCEL)
        self.panel.press(Key.DOWN)
        self.panel.press(Key.ENTER)
        self.panel.adc(15100)
        self.assertAlmostEqual(self.panel.view().value, 1.5 + 4 * 0.30103)
        with TemporaryDirectory() as directory:
            path = Path(directory) / "settings.txt"
            self.panel.save(path)
            with Panel(path) as resumed:
                self.assertEqual(resumed.view().mode, Mode.F)
                self.assertEqual(resumed.view().slope, 4)
                self.assertEqual(resumed.view().intercept, 1.5)

    def test_bad_calibration_and_corrupt_settings_are_atomic(self):
        self.panel.select_mode(Mode.C)
        self.panel.press(Key.ENTER)
        self.panel.press(Key.ENTER)
        for concentration in (1, 2):
            self.panel.set_number(concentration)
            self.panel.press(Key.ENTER)
        self.assertEqual(self.panel.view().curve_count, 0)
        with TemporaryDirectory() as directory:
            path = Path(directory) / "invalid.txt"
            path.write_text("PE5400-PANEL-1\n0 99999 invalid\n", encoding="ascii")
            with self.assertRaises(ValueError):
                self.panel.load(path)
        self.assertEqual(self.panel.view().wavelength_tenths, 5460)

    def test_failed_replace_preserves_previous_settings(self):
        with TemporaryDirectory() as directory:
            path = Path(directory) / "settings.txt"
            self.panel.save(path)
            old = path.read_bytes()
            self.panel.select_mode(Mode.F)
            with patch("firmware_reconstruction.panel.os.replace", side_effect=OSError("read-only")):
                with self.assertRaises(OSError):
                    self.panel.save(path)
            self.assertEqual(path.read_bytes(), old)
            self.assertEqual(list(Path(directory).iterdir()), [path])
