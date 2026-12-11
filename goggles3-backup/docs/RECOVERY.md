# DJI Goggles 3 — recovery documentation

Backup of 2026-12-04. Unit `e3t_zv902`, production SN `<SN removido>`, board `<SN removido>`,
hardware `04.04.01.00`, firmware 01.00.1600 (2805 = 10.00.67.17, 2803 = 22.11.11.52,
1403 = 48.00.00.84). The device facts are in `../device-info/`.

## 1. Important limits (read first)

- **A verified backup does not guarantee recovery.** The SHA-256 values prove only that the files
  on the Mac are the bytes read from the goggles. They do not prove that writing them back makes the
  unit work.
- **Restore needs a booted Android with ADB.** There is no known path to write the eMMC if Android
  does not boot (see section 4).
- **The live partitions were mounted read-write during the copy.** `userdata`, `blackbox`, `cali`,
  `cache`, `factory`, `upgrade`, `media` and `env` can change while they are read. Their images are
  "crash-consistent" at best: like a power cut at that moment. A `DIFF` between the host hash and
  the second on-device hash shows that the partition changed between the two reads. The file-level
  tar copies of `/cali` and `/factory_data` are the cleaner copy of those files.
- **Not backed up / not accessible:**
  - eMMC RPMB area (no `mmcblk0rpmb` node exposed). It may hold anti-rollback or secure data.
  - eMMC registers (CID, CSD, ext_csd). CID/CSD are recorded as text. ext_csd is not exposed.
    These are chip identity and settings, not restorable data.
  - Internal modem / Sparrow2 / other chips' own flash (radio MCU, Iris6 display chip).
  - SoC fuses / OTP and keys inside the TEE (`tos`), which are encrypted.
  - The microSD card (`mmcblk1`). It is user media, not system data. Copy it on its own if needed.
- **Encrypted / signed images.** `normal*` (kernel), `tos*`, `scp*` and `mmcblk0boot0/1` are signed
  and encrypted by DJI. They can be written back byte-for-byte, but they cannot be changed or
  rebuilt. Anti-rollback may block an older image.
- **This method was not tested by a restore.** On purpose: a test restore is destructive.
- **Results of the copy checks (2026-12-04):**
  - Partition copies: 24 of 26 match a second on-device read. `blackbox` and `userdata` did not,
    because the goggles write logs and settings to them all the time.
  - Full image: 30 pieces of 256 MiB. 17 match a second read. The 13 that differ all fall in
    `blackbox` / `userdata` (2128–6704 MiB).
  - Cross-check: the image cut by partition offsets is equal to the partition copy for 21 of 24
    partitions. The exceptions are `blackbox`, `userdata` and `cali_raw1`.
  - `cali_raw1` is a **live record**: the goggles rewrite it every few minutes. Between 09:03 and
    09:26, 12 bytes changed in 2 mirrored copies (a header checksum and 3 text digits, like a
    counter). Both states are saved (`cali_raw1.img`, `cali_raw1.later-from-raw.img`).
    `cali_raw2` did not change.
  - `panic` and `meta_raw` are empty (16 MiB of zeros, same SHA-256).
  - A single 7.8 GB `adb exec-out` stream hung at 2.86 GB. The chunked method with a timeout is in
    `scripts/dump_raw_chunks.sh`. Use it for future backups.

## 2. Storage map

eMMC `mmcblk0`, 7,818,182,656 bytes (part name `8GTF4R`, manfid 0x15, date 05/2025, health
`life_time 0x01 0x01`, `pre_eol 0x01` = normal). Plus `mmcblk0boot0` and `mmcblk0boot1`
(4 MiB each, the encrypted bootloader "bootarea").

See `../MANIFEST.tsv` for every image with size and SHA-256.

| # | name | size | mount | role | class |
|---|---|---|---|---|---|
| p1 | gpt | 16 MiB | – | partition table area | G4 |
| p2 | env | 16 MiB | – | `unrd` key/value: slot state, counters | G4 |
| p3 | panic | 16 MiB | – | kernel panic log | G4 |
| p4 | factory | 16 MiB | /factory_data | device cert `device.p12`, IDs, camera cali | G4 |
| p5 | cali | 16 MiB | /cali | radio (SDR nvram, `amt.bin`, `rf_nvram.bin`), camera, wireless cali | G4 |
| p6 | meta_raw | 16 MiB | – | raw metadata | G4 |
| p7/p8 | scp / scp_2 | 16 MiB | – | coprocessor firmware, A/B | G4 |
| p9/p10 | tos / tos_2 | 16 MiB | – | TrustZone OS, A/B | G4 |
| p11/p12 | normal / normal_2 | 32 MiB | – | kernel ("boot"), A/B | G4 |
| p13/p14 | system / system_2 | 624 MiB | / (dm-verity) | Android 9 system, A/B | G3 (inactive only) |
| p15/p16 | vendor / vendor_2 | 144 MiB | /vendor | vendor, A/B | G3 (inactive only) |
| p17 | factory_raw | 16 MiB | – | raw factory data | G4 |
| p18/p19 | cali_raw1/2 | 8 MiB | – | raw calibration copies | G4 |
| p20 | cache | 336 MiB | /cache | OTA staging | G3 |
| p21 | blackbox | 3.97 GiB | /blackbox | flight logs, DVR data | G2 |
| p22 | userdata | 512 MiB | /data | Android data, settings | G2 |
| p23 | upgrade | 612 MiB | /blackbox/upgrade | signed firmware package | G3 |
| p24 | media | 140 MiB | /mnt/media_rw/emulated | internal media | G2 |

Active slot: **1** (`androidboot.slot_suffix=1`, `slot_1.status_active 1`). Slot 2 is marked
bootable and successful. It likely holds the firmware from before the 2026-11-29 update. This is not
checked.

## 3. What is in this backup

| Folder | Content |
|---|---|
| `raw/` | full image of `mmcblk0` (user area) |
| `partitions/` | one image per partition + `mmcblk0boot0/1` |
| `files/` | `cali.tar`, `factory_data.tar` (file-level copies) |
| `firmware/` | the signed DJI package 01.00.1600 from `/blackbox/upgrade/part_a` |
| `device-info/` | getprop, cmdline, partitions, mounts, `unrd`, eMMC sysfs, DUML identity |
| `scripts/` | the DUML ADB script, the dump script, `verify_backup.sh` |
| `logs/` | the log of each step |

Run `scripts/verify_backup.sh` to check the backup offline.

## 4. Recovery mechanisms

| Mechanism | Works when | Can it fix a unit that does not boot? | Status |
|---|---|---|---|
| DJI Fly / DJI Assistant 2 firmware update | Android boots, DUML on USB works | No. It needs a running system. It can fix a bad *inactive* slot or apply a new update. | official, not tested here |
| A/B slot fallback (`unrd -s slot_N.status_active`) | Android boots with ADB root | Yes, if the other slot is good and the bootloader still boots. This writes `env` (G4): emergency use only. | community (ggurov), not tested here |
| `dd` of a saved image to the **inactive** slot, then flip slot | Android boots with ADB root | Yes, for system/vendor/kernel damage on one slot | community, not tested here |
| toolya / ADB enable | Android boots far enough for `dji_network` to answer DUML | Only if it gets that far | tested here (enable only) |
| fastboot | – | No. The AP has no fastboot. The `18d1:d00d` fastboot belongs to the internal modem. | per research |
| SoC download mode (Unisoc BROM, `1782:4d00`) | – | Not seen on this unit. DJI-signed FDL loaders are needed. Practically not usable. | unconfirmed |
| eMMC chip-off / ISP (direct wiring to the chip) | hardware lab | Possibly: write `raw/` + `boot0/1` straight to the chip | not tested by anyone public; needs micro-soldering |
| DJI service / repair | always | yes (replacement) | paid; the device may be flagged after rooting |

**Answer to "Is recovery possible if Android fails to boot?"**
Not with software that is known today. If the bootloader still starts the other slot, the A/B
fallback can save it. If both slots fail, or `gpt`, `env` or `boot0/1` are damaged, the only
choices are eMMC chip-level reflash (hardware work, not proven on this model) or DJI repair. This
is why `SAFETY_GATES.md` forbids writes to the active slot and to every G4 area.

## 5. Restore procedures (only for emergency, only after a new risk analysis)

Preconditions: goggles boot, ADB enabled with `scripts/duml_adb_enable.py --enable --i-approve`,
battery > 50 %.

1. Find the damaged partition. Compare its on-device hash with `MANIFEST.tsv`:
   `adb shell sha256sum /dev/block/by-name/<name>`
2. If it is on the **inactive** slot, write it back:
   `adb push partitions/<name>.img /data/local/tmp/` and then
   `adb shell dd if=/data/local/tmp/<name>.img of=/dev/block/by-name/<name> bs=1M conv=fsync`.
   Check it with `sha256sum`.
3. A partition on the active slot: do not write it live. Restore the inactive copy, flip the slot
   (G4: emergency only), reboot, then restore the old active one.
4. `cali` / `factory`: prefer copying single files from `files/*.tar`, not the whole partition.
5. Never write `gpt`, `env`, `boot0/1` unless a full analysis says that nothing else is left.
   `boot0/1` are also write-protected by the eMMC by default.

## 6. Sources

- grom-labs/toolya: README, `core/src/lib.rs` (ADB enable protocol, warnings on dm-verity brick)
- ggurov/dji-goggles3-display-unit: `RETAIL_ROOT.md`, `AGENTS.md` §7 §12, `RUNBOOK.md` §6,
  `FIRMWARE_CONTAINERS_AND_DUML.md` §3, `retail_root/enable_adb.py`
- o-gs/dji-firmware-tools: `dji_imah_fwsig.py`. No zv902 keys. It cannot re-sign images.
- fpv-wtf/wtfos and margerine: no Goggles 3 support.
