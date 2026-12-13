# DJI Goggles 3 — original-state backup (2026-12-04)

**PRIVATE. Keep local. Never upload, never commit to git.** This backup holds the device certificate and
private key (`factory_data/device.p12`), serial numbers, the `wifi_key` (in `device-info/identity.txt`),
calibration and flight logs.

Unit: `e3t_zv902`, SN `<SN removido>`, firmware 01.00.1600, Android 9 (userdebug, test-keys),
kernel 5.4.123-rt59, Unisoc AArch64 4x A55, eMMC 7.82 GB (`8GTF4R`), retail (`mp_state=production`,
`secure_debug=0`, dm-verity on, SELinux enforcing). Active slot 1.

| Read | For |
|---|---|
| `docs/SAFETY_GATES.md` | rules before every experiment |
| `docs/RECOVERY.md` | storage map, limits, recovery options, restore steps |
| `MANIFEST.tsv` | every file: expected size, SHA-256, source, check result |
| `SHA256SUMS` | all hashes (`scripts/verify_backup.sh` checks them offline) |

Check the backup: `scripts/verify_backup.sh` → must say `ALL OK`.

Enable ADB again (temporary, gone after power off; needs your OK each time):
```
cd /tmp && ~/Documents/Pedro/goggles3-analog-sdr/goggles3-backup/scripts/.venv/bin/python -I \
  ~/Documents/Pedro/goggles3-analog-sdr/goggles3-backup/scripts/duml_adb_enable.py --enable --i-approve \
  --out ~/Documents/Pedro/goggles3-analog-sdr/goggles3-backup/logs/enable_$(date +%s)
```

## What was done (all reads, except the one approved ADB enable)

1. USB: `2ca3:0020`, RNDIS + mass storage (SD card) + 5 DUML bulk interfaces. Mac SD-card mount
   was unmounted to stop macOS writing index files.
2. DUML identity handshake (read-only): zv902, 01.00.1600.
3. ADB enable: one DUML command `07/64` (`550e04662a1b112740076401349d`). Result: root ADB.
   Not persistent. No cmd_id scan, no SELinux change, nothing installed.
4. Read-only commands: getprop, cmdline, partitions, mounts, `unrd`, eMMC sysfs.
5. `dd if=` reads of `mmcblk0boot0/1`, 24 partitions, full `mmcblk0`. `tar` of `/cali`, `/factory_data`.
   `cat` of the signed firmware package.
6. SHA-256 on the Mac, plus a second SHA-256 on the device and an offline cross-check.

Not covered: RPMB, ext_csd, other chips' flash, SoC fuses / TEE keys, the microSD card. See RECOVERY.md §1.
