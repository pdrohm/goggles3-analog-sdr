# Offline library validation

`elf_validate.py` validates local files before `install_mods.py` sends any ADB command.
It performs no device I/O, network access, subprocess execution or library loading.
Python's standard library is sufficient.

The previous `e_machine`-only test accepted AArch64 executables and malformed files
with an architecture value at byte 18. The installer now requires:

- ELF64, little-endian, version 1, AArch64, `ET_DYN`;
- bounded, complete header/segment/section tables;
- no `PT_INTERP` or `DF_1_PIE` executable metadata;
- for mods, a defined global/weak, default/protected `STT_FUNC` export named
  `odji_mod_entry` in the dynamic symbol table;
- a 64 MiB host input bound before parsing.

`libodji_loader.so` is validated without a module entry requirement because its
initialization uses a constructor. Its ELF shape and executable checks still apply.
The existing dry-run, root check, ownership flag and device write paths are unchanged.

Run the rejection matrix and pre-ADB installer tests from the repository root:

```sh
python3 -m unittest discover -s mods/host -p test_elf_validate.py -v
```

Synthetic fixtures are assembled in memory and never executed. The tests cover
truncation, table bounds, wrong architecture/class/endianness, executables, hidden/
local/object/undefined entries, ordinary `.symtab` impostors, malformed strings,
the constructor-loader exception, and refusal before ADB even with write flags.

## Limits

This is structural validation, not a sandbox or an authenticity check. It cannot
prove a module's safety, ABI/API version, imported-library availability, firmware
compatibility, SELinux permissions, or behavior after `dlopen`.
Entry lookup deliberately requires ordinary section metadata; extended numbering
and sectionless modules are refused rather than guessed at. Ordinary NDK strip
output retains `.dynsym`; custom section-removal pipelines need separate support.
No device-facing operation was performed to develop or test this change.
