#!/usr/bin/env python3
"""Offline rejection matrix and installer pre-I/O regression tests (MIT)."""
import contextlib
import io
from pathlib import Path
import struct
import tempfile
import unittest
from unittest.mock import patch

import elf_validate
from elf_validate import ElfValidationError, validate_bytes, validate_library
import install_mods


def image():
    """Independent ELF64 schema fixture; intentionally never executed.

    Fixed offsets: ELF header 0, PH 64, dynamic 128, strings 160,
    dynsym 192, RET instruction 240, four section headers 256.
    """
    data = bytearray(512)
    ident = b"\x7fELF\x02\x01\x01" + bytes(9)
    struct.pack_into("<16sHHIQQQIHHHHHH", data, 0, ident, 3, 183, 1,
                     0, 64, 256, 0, 64, 56, 1, 64, 4, 0)
    struct.pack_into("<IIQQQQQQ", data, 64, 2, 4, 128, 0, 0, 32, 32, 8)
    struct.pack_into("<qQqQ", data, 128, 0x6ffffffb, 0, 0, 0)
    strings = b"\0odji_mod_entry\0other\0"
    data[160:160 + len(strings)] = strings
    struct.pack_into("<IBBHQQ", data, 216, 1, 0x12, 0, 3, 0x1000, 4)
    data[240:244] = bytes.fromhex("c0035fd6")
    struct.pack_into("<IIQQQQIIQQ", data, 320, 0, 3, 2, 0, 160, len(strings), 0, 0, 1, 0)
    struct.pack_into("<IIQQQQIIQQ", data, 384, 0, 11, 2, 0, 192, 48, 1, 1, 8, 24)
    struct.pack_into("<IIQQQQIIQQ", data, 448, 0, 1, 6, 0x1000, 240, 4, 0, 0, 4, 0)
    return data


def changed(offset, fmt, value):
    data = image()
    struct.pack_into(fmt, data, offset, value)
    return data


class ValidationTests(unittest.TestCase):
    def test_valid_exported_function_and_file_api(self):
        self.assertTrue(validate_bytes(image()).entry_found)
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "mod.so"
            path.write_bytes(image())
            self.assertEqual(validate_library(path).machine, 183)

    def test_header_rejections(self):
        for offset, fmt, value in [(0, "B", 0), (4, "B", 1), (5, "B", 2),
                                   (6, "B", 0), (16, "H", 2), (18, "H", 62),
                                   (20, "I", 0), (52, "H", 63)]:
            with self.subTest(offset=offset), self.assertRaises(ElfValidationError):
                validate_bytes(changed(offset, "<" + fmt, value))

    def test_every_truncated_header_is_refused(self):
        for length in range(64):
            with self.subTest(length=length), self.assertRaises(ElfValidationError):
                validate_bytes(image()[:length])

    def test_program_and_section_table_bounds(self):
        cases = [(32, "Q", 2**64 - 1), (40, "Q", 2**64 - 1),
                 (54, "H", 55), (56, "H", 0xffff), (58, "H", 63),
                 (60, "H", 0), (72, "Q", 500), (416, "Q", 513)]
        for offset, fmt, value in cases:
            with self.subTest(offset=offset), self.assertRaises(ElfValidationError):
                validate_bytes(changed(offset, "<" + fmt, value))

    def test_interpreter_and_pie_are_refused_even_for_loader(self):
        for data in [changed(64, "<I", 3), changed(136, "<Q", 0x08000000)]:
            with self.subTest(), self.assertRaises(ElfValidationError):
                validate_bytes(data, require_entry=False)

    def test_truncated_dynamic_table(self):
        with self.assertRaisesRegex(ElfValidationError, "dynamic"):
            validate_bytes(changed(96, "<Q", 31))

    def test_hidden_local_object_undefined_entries_are_refused(self):
        for offset, fmt, value in [(220, "B", 0x02), (220, "B", 0x11),
                                   (221, "B", 1), (221, "B", 2),
                                   (222, "H", 0), (222, "H", 99)]:
            with self.subTest(offset=offset, value=value), self.assertRaisesRegex(
                    ElfValidationError, "odji_mod_entry"):
                validate_bytes(changed(offset, "<" + fmt, value))

    def test_weak_and_protected_function_exports_are_accepted(self):
        self.assertTrue(validate_bytes(changed(220, "<B", 0x22)).entry_found)
        self.assertTrue(validate_bytes(changed(221, "<B", 3)).entry_found)

    def test_normal_symtab_does_not_count_as_dynamic_export(self):
        with self.assertRaisesRegex(ElfValidationError, "odji_mod_entry"):
            validate_bytes(changed(388, "<I", 2))

    def test_malformed_symbol_metadata_is_refused(self):
        for offset, fmt, value in [(440, "Q", 0), (440, "Q", 23),
                                   (424, "I", 99), (324, "I", 1),
                                   (216, "I", 999)]:
            with self.subTest(offset=offset), self.assertRaises(ElfValidationError):
                validate_bytes(changed(offset, "<" + fmt, value))

    def test_unterminated_dynamic_string_is_refused(self):
        data = image()
        data[160:182] = b"x" * 22
        with self.assertRaisesRegex(ElfValidationError, "unterminated"):
            validate_bytes(data)

    def test_sectionless_loader_is_allowed_but_unverifiable_mod_is_refused(self):
        data = image()
        struct.pack_into("<Q", data, 40, 0)
        struct.pack_into("<H", data, 60, 0)
        self.assertFalse(validate_bytes(data, require_entry=False).entry_found)
        with self.assertRaisesRegex(ElfValidationError, "section headers"):
            validate_bytes(data)

    def test_host_file_size_bound(self):
        with patch.object(elf_validate, "MAX_LIBRARY_BYTES", 511):
            with self.assertRaisesRegex(ElfValidationError, "size bound"):
                validate_bytes(image())
            with tempfile.TemporaryDirectory() as directory:
                path = Path(directory) / "oversize.so"
                path.write_bytes(image())
                with self.assertRaisesRegex(ElfValidationError, "size bound"):
                    validate_library(path)


class InstallerTests(unittest.TestCase):
    def test_constructor_loader_does_not_need_mod_entry(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "loader.so"
            path.write_bytes(changed(222, "<H", 0))
            install_mods.check_arch([(str(path), "/vendor/libodji_loader.so", "loader")])
            with self.assertRaises(SystemExit):
                install_mods.check_arch([(str(path), "/vendor/mod_example.so", "example")])

    def test_invalid_module_is_refused_before_any_adb_call_even_with_write_flags(self):
        with tempfile.TemporaryDirectory() as directory:
            (Path(directory) / "libodji_loader.so").write_bytes(image())
            (Path(directory) / "mod_analog_menu.so").write_bytes(changed(64, "<I", 3))
            args = ["install_mods.py", "--build-dir", directory, "--yes", "--i-own-this-device"]
            with patch("sys.argv", args), patch.object(install_mods, "adb") as device:
                with contextlib.redirect_stdout(io.StringIO()), self.assertRaises(SystemExit):
                    install_mods.main()
                device.assert_not_called()


if __name__ == "__main__":
    unittest.main()
