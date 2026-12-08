from io import BytesIO
import unittest

from firmware_reconstruction.serial_port import CommandLines, enter_update, exchange


class ScriptedPort:
    def __init__(self, replies):
        self.replies = replies
        self.received = bytearray()
        self.sent = []

    @property
    def in_waiting(self):
        return len(self.received)

    def write(self, data):
        self.sent.append(data)
        self.received.extend(self.replies[data])
        return len(data)

    def read(self, size):
        data = bytes(self.received[:size])
        del self.received[:size]
        return data


class SerialTests(unittest.TestCase):
    def test_split_commands_and_recovery_after_invalid_input(self):
        lines = CommandLines()
        self.assertEqual(list(lines.feed(b"con")), [])
        self.assertEqual(list(lines.feed(b"nect\r\ngetwl\r")), [b"connect", b"getwl"])
        self.assertEqual(list(lines.feed(b"x" * 31 + b"\rge\x001\nsa 8\r")), [None, None, b"sa 8"])

    def test_terminal_preserves_async_lines_and_raw_prompt(self):
        port = ScriptedPort({b"getwl\r": b"WL= 546.0\r\ngetwl\r\n 546.0\r\n>"})
        output = BytesIO()
        exchange(port, "getwl", output, timeout=1)
        self.assertEqual(output.getvalue(), port.replies[b"getwl\r"])

    def test_update_uses_echo_instead_of_waiting_for_command_prompt(self):
        port = ScriptedPort({b"connect\r": b"connect\r\nok.\r\n>",
                             b"gettype\r": b"gettype\r\nPE-5400UV\r\n>", b"ud\r": b"ud\r\n"})
        enter_update(port, BytesIO(), timeout=1)
        self.assertEqual(port.sent, [b"connect\r", b"gettype\r", b"ud\r"])
        port.replies[b"gettype\r"] = b"gettype\r\nOther\r\n>"
        port.sent.clear()
        with self.assertRaisesRegex(ValueError, "PE-5400UV"):
            enter_update(port, BytesIO(), timeout=1)
        self.assertEqual(port.sent, [b"connect\r", b"gettype\r"])
