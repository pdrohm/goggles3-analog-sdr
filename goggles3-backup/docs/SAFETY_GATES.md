# DJI Goggles 3 — safety gates for all future experiments

Unit: Goggles 3, codename `e3t_zv902`, production SN `<SN removido>`, firmware 01.00.1600
(module 2805 = 10.00.67.17), active slot 1. Backup date: 2026-12-04.

The main fact that drives every gate below:

> **There is no known way to restore this unit if Android does not boot to ADB.**
> No fastboot, no USB mass storage of the eMMC, no usable SoC download mode, no DJI unbrick
> tool. A backup can only be written back while the goggles still boot and ADB works.
> See `RECOVERY.md`.

## Risk classes

| Class | What | Rule |
|---|---|---|
| **G0: read only** | `getprop`, `cat`, `ls`, `dd if=` (reads), `sha256sum`, DUML identity handshake | Allowed. Log the command. |
| **G1: runtime only, lost on reboot** | toolya `07/64` ADB enable, `setprop` of non-`persist.` props, starting or stopping a process, files in `/tmp` | Needs an explicit "yes" each session. Must be gone after a power cycle. |
| **G2: persistent, user data** | writes to `/data`, `/blackbox` (not `/blackbox/upgrade`), the SD card | Needs an explicit "yes". Make a fresh backup of the affected partition first. |
| **G3: persistent, system** | `remount,rw`, any write to `/vendor`, `/system`, `/cache`, `/blackbox/upgrade`, `persist.*` props, `/vendor/etc/init/*.rc`, SELinux policy files, toolya `natartos install` | Needs an explicit "yes" and a written restore plan. **Only on the inactive slot (2), never on the active slot (1).** |
| **G4: forbidden in this project** | any write to `gpt`, `env` (incl. `unrd -s`), `mmcblk0boot0/1`, `normal*`, `tos*`, `scp*`, `cali`, `cali_raw1/2`, `factory`, `factory_raw`, `meta_raw`, `panic`; `burn_otp`, `create_partition`, `clr_factory`; eMMC `mmc` commands (ext_csd, boot-config, write-protect); flashing firmware; radio/modem (`/cali/sdr`, Sparrow2) changes; disabling dm-verity and then changing `/system`; SELinux changes | Do not do it. Re-open the risk analysis first. |

## Rules for every session

1. **Check the backup first.** Before any G2 or G3 step, run
   `scripts/verify_backup.sh`. It must say `ALL OK`.
2. **One change at a time.** Write down the exact command, the files it touches, and how to undo it
   before you run it.
3. **Never write to the active slot.** The active slot is in `unrd` (`slot_1.status_active`).
   Check it every session: `adb shell unrd | grep status_active`.
4. **Never reboot after a change to `/system` while dm-verity is off.** toolya warns: dm-verity
   mode 2 (`restart_on_corruption`) can brick the unit, and there is no known recovery.
5. **Keep battery above 50 %** and the USB cable connected during G2/G3 work.
6. **Stop on surprise.** An unknown error, an unexpected reboot, or a USB layout change means stop
   and analyse. Do not retry.
7. **No cmd_id scanning on DUML.** Send only commands whose effect is documented.
8. **No firmware or OTA updates from DJI Fly** while experiments are in progress, without a fresh backup.
   An OTA writes the inactive slot and flips `env`.
9. **Analog video work runs in RAM or on the SD card first** (G1 / G2), not in system partitions.
10. **Sensitive data stays local.** The backup holds `device.p12` (device certificate and private
    key), serial numbers, the `wifi_key`, and flight logs. Never upload it, never commit it to git,
    never paste it into a chat or web tool.

## Before any G3 step: checklist

- [ ] `verify_backup.sh` says `ALL OK`.
- [ ] Target is on the inactive slot.
- [ ] Original bytes of the target are in the backup, with a known SHA-256.
- [ ] Undo command is written down and was read back.
- [ ] You gave an explicit "yes" for this exact command.
