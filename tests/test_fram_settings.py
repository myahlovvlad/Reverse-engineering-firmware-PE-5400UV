from struct import pack
import unittest

from firmware_reconstruction.panel import Mode, Panel
from tools.fram_settings import read_curves, read_settings, to_panel_settings, update_mode


class FramSettingsTests(unittest.TestCase):
    def setUp(self):
        self.image = bytearray([0x5a]) * 32768
        self.image[0x3459] = 1
        self.image[0x345e] = 0x55
        self.image[0x534e:0x5352] = pack(">f", 546.0)
        self.image[0x5352] = 0x55

    def test_read_and_update_changes_only_persistent_fields(self):
        self.assertEqual(read_settings(self.image), ("A", 546.0))
        changed = update_mode(self.image, "T")
        self.assertEqual(read_settings(changed), ("T", 546.0))
        self.assertEqual(self.image[0x3459], 1)
        offsets = {i for i, (old, new) in enumerate(zip(self.image, changed)) if old != new}
        self.assertEqual(offsets, {0x3459})

    def test_rejects_partial_uninitialized_or_invalid_data(self):
        with self.assertRaises(ValueError):
            read_settings(self.image[:-1])
        with self.assertRaises(ValueError):
            read_settings(bytes(32768))
        for value in (float("nan"), 189.9, 1000.1):
            self.image[0x534e:0x5352] = pack(">f", value)
            with self.assertRaises(ValueError):
                read_settings(self.image)

    def test_original_curve_record_uses_fixed_columns_and_slot_size(self):
        # Two standards from the original firmware's C-mode session in Renode.
        record = (bytes.fromhex("3eccdd15 3e642a72") + bytes(28) +
                  bytes.fromhex("40000000 3f800000") + bytes(28) +
                  bytes.fromhex("44088000 40b47a9c be836c84 3f800000 02"))
        self.image[0x0971:0x09ca] = record
        self.image[0x09ca:0x0a23] = record
        self.image[0x1ad3] = 2
        curves = read_curves(self.image)
        self.assertEqual(len(curves), 2)
        self.assertEqual(curves[1]["wavelength_nm"], 546.0)
        self.assertAlmostEqual(curves[0]["slope"], 5.64, places=3)
        self.assertAlmostEqual(curves[0]["intercept"], -0.257, places=3)
        self.assertEqual(curves[0]["correlation"], 1.0)
        self.assertEqual([point["concentration"] for point in curves[0]["points"]], [2.0, 1.0])
        with Panel() as panel:
            panel.restore(to_panel_settings(self.image))
            self.assertEqual(panel.view().mode, Mode.A)
            self.assertEqual(panel.view().wavelength_tenths, 5460)
            self.assertEqual(panel.view().curve_count, 2)
            self.assertEqual(panel.curve_points(1), [(point["absorbance"], point["concentration"])
                                                    for point in curves[1]["points"]])
        self.image[0x09ca + 88] = 10
        with self.assertRaises(ValueError):
            read_curves(self.image)
