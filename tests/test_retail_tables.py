import hashlib
from pathlib import Path
import struct
import tempfile
import unittest

from check_retail_tables import RetailImage, check_table


class RetailTableTest(unittest.TestCase):
    def test_pointer_table_rejects_truncation_and_wrong_targets(self):
        base = 0x80020000
        data = bytearray(0x800)
        data[:8] = b"PS-X EXE"
        payload = struct.pack("<II", base + 8, base + 12) + b"ONE\0TWO\0"
        struct.pack_into("<II", data, 0x18, base, len(payload))
        data.extend(payload)
        image = RetailImage(bytes(data), hashlib.sha1(data).hexdigest())
        table = {
            "source": "table.c", "symbol": "messages", "address": hex(base),
            "layout": "string", "count": 2,
        }
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            source = root / "table.c"
            for text, error in (
                ('const char *messages[1] = {"ONE"};', "declared 1"),
                ('const char *messages[2] = {"ONE"};', "initialized 1"),
                ('const char *messages[] = {"ONE", "ONE"};', r"\[1\].*retail b'TWO'"),
            ):
                with self.subTest(text=text):
                    source.write_text(text)
                    with self.assertRaisesRegex(ValueError, error):
                        check_table(image, root, table, {})
            source.write_text('const char *messages[] = {"ONE", /* entry 2 */ "TWO",};')
            check_table(image, root, table, {})
            table["layout"] = "function"
            source.write_text("Handler messages[] = { One, Two };")
            check_table(image, root, table, {"One": base + 8, "Two": base + 12})


if __name__ == "__main__":
    unittest.main()
