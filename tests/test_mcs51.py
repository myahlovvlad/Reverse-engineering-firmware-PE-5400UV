import ctypes
import unittest

from emulator.run_renode import IMAGE, build_core


class CoreTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.core = ctypes.CDLL(str(build_core()))
        cls.core.pe_create.argtypes = [ctypes.c_char_p, ctypes.c_int]
        cls.core.pe_create.restype = ctypes.c_void_p
        cls.core.pe_destroy.argtypes = [ctypes.c_void_p]
        cls.core.pe_run.argtypes = [ctypes.c_void_p, ctypes.c_int]
        cls.core.pe_reset.argtypes = [ctypes.c_void_p]
        cls.core.pe_xdata.argtypes = [ctypes.c_void_p, ctypes.c_int]
        for method in ("pe_copy_fram", "pe_load_fram"):
            getattr(cls.core, method).argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.c_int]
        cls.core.pe_pc.argtypes = [ctypes.c_void_p]
        cls.core.pe_sfr.argtypes = [ctypes.c_void_p, ctypes.c_int]
        cls.core.pe_rx.argtypes = [ctypes.c_void_p, ctypes.c_int]
        cls.core.pe_tx.argtypes = [ctypes.c_void_p]
        cls.core.pe_hits.argtypes = [ctypes.c_void_p, ctypes.c_int]
        cls.core.pe_hits.restype = ctypes.c_uint64
        cls.core.pe_key.argtypes = [ctypes.c_void_p, ctypes.c_int, ctypes.c_int, ctypes.c_int]
        cls.core.pe_board_profile.argtypes = [ctypes.c_void_p, ctypes.c_int]
        cls.core.pe_board_value.argtypes = [ctypes.c_void_p, ctypes.c_int]
        cls.core.pe_adc_sample.argtypes = [ctypes.c_void_p, ctypes.c_int]

    def start(self, image):
        machine = self.core.pe_create(image, len(image))
        self.assertTrue(machine)
        self.addCleanup(self.core.pe_destroy, machine)
        return machine

    def test_original_reset_vector(self):
        machine = self.start(IMAGE.read_bytes())
        self.core.pe_run(machine, 1)
        self.assertEqual(self.core.pe_pc(machine), 0x8E4D)
        self.assertEqual(self.core.pe_hits(machine, 0), 1)

    def test_isp_entry_stops_aprom_execution_until_reset(self):
        program = bytes.fromhex(
            "75 f6 87 75 f6 59 75 bf 03 75 89 01 75 8a f0 75 8c ff 75 a8 82 75 88 10 75 87 01 74 42 80 fe"
        )
        machine = self.start(program)
        self.core.pe_run(machine, 96)
        self.assertEqual(self.core.pe_pc(machine), 27)
        self.assertEqual(self.core.pe_sfr(machine, 0xbf), 3)
        self.assertEqual(self.core.pe_sfr(machine, 0x87), 1)
        self.assertEqual(self.core.pe_hits(machine, 27), 0)
        self.core.pe_reset(machine)
        self.core.pe_run(machine, 1)
        self.assertEqual(self.core.pe_hits(machine, 0), 1)

    def test_fram_keeps_movx_data_across_reset(self):
        # Write the last F-RAM byte and the first PPI register.
        machine = self.start(bytes.fromhex("90 7f ff 74 42 f0 90 80 00 74 99 f0 80 fe"))
        self.core.pe_run(machine, 24)
        self.assertEqual(self.core.pe_xdata(machine, 0x7FFF), 0x42)
        self.assertEqual(self.core.pe_xdata(machine, 0x8000), 0x99)
        self.core.pe_reset(machine)
        self.assertEqual(self.core.pe_xdata(machine, 0x7FFF), 0x42)
        self.assertEqual(self.core.pe_xdata(machine, 0x8000), 0)

    def test_fram_snapshot_round_trip_and_rejects_incomplete_file(self):
        machine = self.start(bytes.fromhex("90 7f ff e0 80 fe"))
        image = bytes([0x50]) + bytes(32766) + bytes([0x42])
        out = ctypes.create_string_buffer(len(image))
        self.assertEqual(self.core.pe_load_fram(machine, image, len(image)), 1)
        self.assertEqual(self.core.pe_load_fram(machine, b"\xff", 1), 0)
        self.assertEqual(self.core.pe_copy_fram(machine, out, len(out)), 1)
        self.assertEqual(out.raw, image)
        self.core.pe_run(machine, 12)
        self.assertEqual(self.core.pe_sfr(machine, 0xe0), 0x42)

    def test_stack_above_0x7f_uses_indirect_ram(self):
        # MOV SP,#7F / LCALL 0008 / SJMP $ / MOV A,#42 / RET
        machine = self.start(bytes.fromhex("75 81 7f 12 00 08 80 fe 74 42 22"))
        self.core.pe_run(machine, 20)
        self.assertEqual(self.core.pe_pc(machine), 6)
        self.assertEqual(self.core.pe_sfr(machine, 0x80), 0xFF)
        self.assertEqual(self.core.pe_sfr(machine, 0x81), 0x7F)
        self.assertEqual(self.core.pe_sfr(machine, 0xE0), 0x42)

    def test_mov_direct_from_indirect_ram_writes_the_direct_destination(self):
        # MOV R1,#30 / MOV @R1,#44 / MOV DPL,@R1 / SJMP $
        machine = self.start(bytes.fromhex("79 30 77 44 87 82 80 fe"))
        self.core.pe_run(machine, 16)
        self.assertEqual(self.core.pe_sfr(machine, 0x82), 0x44)

    def test_uart_receive_irq_indirectly_produces_transmit(self):
        image = bytearray.fromhex("75 98 50 75 89 20 75 8d ff 75 88 40 75 a8 90 80 fe")
        image.extend(bytes(0x23 - len(image)))
        # MOV A,SBUF / CLR RI / MOV SBUF,A / CLR ES / RETI
        image.extend(bytes.fromhex("e5 99 c2 98 f5 99 c2 ac 32"))
        machine = self.start(bytes(image))
        self.core.pe_run(machine, 30)
        self.assertEqual(self.core.pe_rx(machine, ord("X")), 1)
        self.core.pe_run(machine, 900)
        self.assertEqual(self.core.pe_hits(machine, 0x23), 1)
        self.assertEqual(self.core.pe_tx(machine), ord("X"))
        self.assertEqual(self.core.pe_tx(machine), -1)

    def test_keypad_rows_only_pull_active_columns_low(self):
        # Configure 8255-like port B as input, assert row 1, read port B in a loop.
        image = bytes.fromhex("90 80 03 74 82 f0 90 80 02 74 fd f0 90 80 01 e0 80 fd")
        machine = self.start(image)
        self.core.pe_run(machine, 30)
        self.assertEqual(self.core.pe_sfr(machine, 0xE0), 0xFF)
        self.assertEqual(self.core.pe_key(machine, 0, 6, 1), 1)
        self.core.pe_run(machine, 30)
        self.assertEqual(self.core.pe_sfr(machine, 0xE0), 0xFF)
        self.assertEqual(self.core.pe_key(machine, 1, 6, 1), 1)
        self.core.pe_run(machine, 30)
        self.assertEqual(self.core.pe_sfr(machine, 0xE0), 0xBF)
        self.assertEqual(self.core.pe_key(machine, 1, 6, 0), 1)
        self.core.pe_run(machine, 30)
        self.assertEqual(self.core.pe_sfr(machine, 0xE0), 0xFF)

    def test_filter_phase_steps_and_home_input(self):
        # PPI control 82h, then descending phases on A[3:0] and read port B.
        program = bytearray.fromhex("90 80 03 74 82 f0 90 80 00")
        for phase in (0x01, 0x09, 0x08, 0x0c, 0x04, 0x06):
            program.extend((0x74, phase, 0xf0))
        program.extend(bytes.fromhex("90 80 01 e0 80 fe"))
        machine = self.start(bytes(program))
        self.assertEqual(self.core.pe_board_profile(machine, 2), 1)
        self.core.pe_run(machine, 80)
        self.assertEqual(self.core.pe_board_value(machine, 0), -1)
        self.assertEqual(self.core.pe_board_value(machine, 4), 5)
        self.assertEqual(self.core.pe_sfr(machine, 0xE0), 0xFD)

    def test_adc_clocks_data_msb_first_across_chip_select(self):
        # Send communication byte 38h (16-bit data read), toggle CS,
        # then sample P1.3 on P1.0 rising edges with RLC.
        program = bytearray.fromhex("c2 91")
        for shift in range(7, -1, -1):
            program.extend((0xc2, 0x90, 0xd2 if 0x38 & (1 << shift) else 0xc2, 0x94, 0xd2, 0x90))
        program.extend(bytes.fromhex("d2 91 c2 91 e4"))
        for bit in range(16):
            if bit == 8:
                program.extend(bytes.fromhex("f5 f0 e4"))
            program.extend(bytes.fromhex("c2 90 d2 90 a2 93 33"))
        program.extend(bytes.fromhex("d2 91 80 fe"))
        machine = self.start(bytes(program))
        self.assertEqual(self.core.pe_board_profile(machine, 1), 1)
        self.assertEqual(self.core.pe_adc_sample(machine, 0x8142), 1)
        self.core.pe_run(machine, 240)
        self.assertEqual(self.core.pe_sfr(machine, 0xF0), 0x81)
        self.assertEqual(self.core.pe_sfr(machine, 0xE0), 0x42)
        self.assertEqual(self.core.pe_board_value(machine, 3), 1)
