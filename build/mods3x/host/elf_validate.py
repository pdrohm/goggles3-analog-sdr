#!/usr/bin/env python3
"""Bounded offline ELF checks for the loader and odji_mod_entry modules.

Original MIT code. No device I/O, external packages, or binary execution.
Structural acceptance does not prove ABI, firmware or SELinux compatibility.
"""
from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path
import struct

# Host resource bound, not a hardware limit. Inspect actual build sizes with
# `stat -c%s mods/build/*.so` before changing the bound.
MAX_LIBRARY_BYTES = 64 * 1024 * 1024
ENTRY_SYMBOL = b"odji_mod_entry"


class ElfValidationError(ValueError):
    """The input cannot be accepted as a loadable OpenDJI library."""


@dataclass(frozen=True)
class ElfReport:
    machine: int
    entry_found: bool


def _range(data: bytes, offset: int, length: int, label: str) -> bytes:
    if offset < 0 or length < 0 or offset > len(data) or length > len(data) - offset:
        raise ElfValidationError(f"{label} extends beyond the file")
    return data[offset:offset + length]


def validate_bytes(data: bytes, *, require_entry: bool = True) -> ElfReport:
    """Require ELF64/LE AArch64 ET_DYN, no interpreter/PIE, and a mod entry.

    Entry lookup uses .dynsym section metadata; sectionless/extended-numbering
    images are deliberately refused when entry verification is needed. A loader
    is checked with require_entry=False because it uses a constructor instead.
    """
    if len(data) > MAX_LIBRARY_BYTES:
        raise ElfValidationError("library exceeds the host size bound")
    header = _range(data, 0, 64, "ELF header")
    ident = header[:16]
    if ident[:4] != b"\x7fELF":
        raise ElfValidationError("not an ELF file")
    if ident[4:7] != b"\x02\x01\x01":
        raise ElfValidationError("requires ELF64, little-endian, ELF version 1")
    (_, kind, machine, version, _, phoff, shoff, _, ehsize,
     phentsize, phnum, shentsize, shnum, _) = struct.unpack("<16sHHIQQQIHHHHHH", header)
    if kind != 3 or machine != 183 or version != 1 or ehsize != 64:
        raise ElfValidationError("requires an AArch64 ET_DYN shared library")
    if phnum == 0xffff or (shoff != 0 and shnum == 0):
        raise ElfValidationError("extended ELF table numbering is unsupported")
    if phnum:
        if phentsize != 56 or phoff < 64:
            raise ElfValidationError("invalid program-header table")
        _range(data, phoff, phnum * phentsize, "program-header table")
    for index in range(phnum):
        fields = struct.unpack_from("<IIQQQQQQ", data, phoff + index * phentsize)
        ptype, _, offset, _, _, filesz, memsz, _ = fields
        if ptype == 3:
            raise ElfValidationError("PT_INTERP executable is not a plugin library")
        payload = _range(data, offset, filesz, "program segment")
        if ptype == 1 and filesz > memsz:
            raise ElfValidationError("load segment file size exceeds memory size")
        if ptype == 2:
            if filesz % 16:
                raise ElfValidationError("truncated dynamic table")
            for position in range(0, filesz, 16):
                tag, value = struct.unpack_from("<qQ", payload, position)
                if tag == 0:
                    break
                if tag == 0x6ffffffb and value & 0x08000000:
                    raise ElfValidationError("DF_1_PIE executable is not a plugin library")

    sections = []
    if shnum:
        if shentsize != 64 or shoff < 64:
            raise ElfValidationError("invalid section-header table")
        _range(data, shoff, shnum * shentsize, "section-header table")
        for index in range(shnum):
            section = struct.unpack_from("<IIQQQQIIQQ", data, shoff + index * shentsize)
            if section[1] not in (0, 8):  # NULL and NOBITS have no file payload.
                _range(data, section[4], section[5], "section payload")
            sections.append(section)
    elif require_entry:
        raise ElfValidationError("dynamic entry cannot be verified without section headers")

    found = False
    for section in sections:
        if section[1] != 11:  # SHT_DYNSYM, never an ordinary .symtab.
            continue
        offset, size, link, entsize = section[4], section[5], section[6], section[9]
        if entsize != 24 or size % entsize or link >= len(sections):
            raise ElfValidationError("invalid dynamic symbol table")
        strings_section = sections[link]
        if strings_section[1] != 3:
            raise ElfValidationError("dynamic symbols must link to a string table")
        strings = _range(data, strings_section[4], strings_section[5], "dynamic strings")
        for position in range(offset, offset + size, entsize):
            name, info, other, index, _, _ = struct.unpack_from("<IBBHQQ", data, position)
            if name >= len(strings):
                raise ElfValidationError("symbol name is outside its string table")
            end = strings.find(b"\0", name)
            if end < 0:
                raise ElfValidationError("unterminated dynamic symbol name")
            if (strings[name:end] == ENTRY_SYMBOL and info >> 4 in (1, 2)
                    and info & 15 == 2 and other & 3 in (0, 3)
                    and 0 < index < len(sections)):
                found = True
    if require_entry and not found:
        raise ElfValidationError("missing defined, exported odji_mod_entry function in .dynsym")
    return ElfReport(machine=machine, entry_found=found)


def validate_library(path: str | Path, *, require_entry: bool = True) -> ElfReport:
    with Path(path).open("rb") as stream:
        data = stream.read(MAX_LIBRARY_BYTES + 1)
    return validate_bytes(data, require_entry=require_entry)
