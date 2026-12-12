# Local artifacts that are NOT in git

All under `~/Documents/Pedro/drone/` (private working folder) unless noted. SHA-256 computed 2026-12-12.
Never commit or upload these (keys, serials, DJI firmware, private recordings).

| Artifact | Path | Size | SHA-256 / note |
|---|---|---|---|
| Full goggles backup (partitions, firmware, keys: `device.p12`, serials, `wifi_key`) | `goggles3-backup/` | 16 GB | own manifest: `SHA256SUMS` = `382442d00b4a94eb7e61d73d4128c1c25a973f5116cbd804ef86f4f2d94a25c1`, `MANIFEST.tsv` = `e97dd484a2aa6081ca56bb69eddd33117421de5fc4ee41359b51704f459e1564`; check with `goggles3-backup/scripts/verify_backup.sh` → `ALL OK` |
| Decrypted radio AP ITCM dump (build 38460) | `s2_plain/ap_itcm.bin` | 319488 | `dd0d4ee153c8409775197f99a33d0128cee50eb297e32c310054a87d1d7a6e81` |
| L1C band table dump | `s2_plain/l1c_band.bin` | 10240 | `760ae365d1cc56f15d813c762d69bdd39938e054b8a7ecd1859b46220234a4fa` |
| LK UART log of the dump | `s2_plain/lk_uart_stage.log` | 3498 | `54435ac99da534671ca547e9b876a39cb8d2e709265608f42750aa5dedcae015` |
| DJI UI library (for menu RE) | scratch `g3lib/libew_gls.so` (session scratch folder; may be gone) | — | `3021cebd64993711a922647afed2b0694c74db0004bef6a7e3e8804cfb9cff61`; re-extract from the backup's `/system` |
| Reference recording, centred, live settings (bench input) | `resultados/casa2/rec3/centro/f8rec_bw4_a2e.rec` | 32 MiB | `9d80a1007766bbb34970377d0f5417431a83b660f75078307393c823986565c5` |
| Same scene, second take | `resultados/casa2/rec3/centro/f8rec_bw4_a2e_b.rec` | 32 MiB | `d38a6146c1cc8fea27925912df35ad1a97c4dcfb9083fd1ce21b112106a5ce38` |
| Pause-marked recording (100 % fields right) | `resultados/casa2/rec3/f8rec/f8rec_pausas2.rec` | | `f9d3b84692b78aaa79cd43a4b37e566bc5daa747cc21ec7bc7cac7b636135797` |
| Colour recording (3-process era) | `resultados/casa2/rec3/f8rec/f8rec_cor1.rec` | | `2293872b930afe140def8f3b6be95e696a09b30446ba794e99e55655f0b98db8` |
| Gain-locked recording (old format) | `resultados/casa2/rec3/f8rec/f8rec_g10.rec` | | `b50d0686be3ae9d644514fe4dfa75c1ad2a75b7445aaca76761576ec703931fa` |
| First pause-mark try | `resultados/casa2/rec3/f8rec/f8rec_pausas.rec` | | `ea97cfa8c9fce6c3d8ee99a1b4c1a4e297d87004632cf4da12e9cfe67087d33f` |
| 20 MHz recordings | `resultados/casa2/rec3/bw5/f8rec_bw5_a2c.rec`, `f8rec_bw5dec_a2c.rec`, `f8rec_bw5dec2_a2c.rec` | | `169ec93d…09ac`, `82a5a3f3…dd1a`, `1604e582…cacc7` |
| All other recordings | `resultados/casa2/rec3/` (centre sweep, f8on, scan1/2, ram1/2, s8, sweep, n0a2c, n0a36), `resultados/passo7_iq/` (first captures: r4m, raw, r2m, r2mb, rec), `resultados/casa1/` (`*.f32`) | 1.3 GB + 222 MB + 38 MB | not individually hashed |
| Third-party clones | `referencias/` (OpenDJI, shramko ×2, goggles3-analog, OpenG3) | 95 MB | revisions in `docs/REFERENCES.md` |
| Unrelated | `radio-backup-NONAME-*` (radio controller backup), `meteor75prov2/` | | not part of this project |

Deployed binaries (in git, for cross-checking the goggles):

| File | md5 | Goggles path |
|---|---|---|
| `build/fpvd/s2_sdr_fpvd` (v0.3) | `369f193964a32dcbc010aa568fd0c17b` | `/data/local/tmp/s2_sdr_fpvd.v03` |
| `versoes/2026-12-11e_v0.2_linha_a_linha/s2_sdr_fpvd` | `8292e520d25861a7ff3dc4921aa32917` | `.v02` |
| `versoes/2026-12-11d_partida_automatica/s2_sdr_fpvd` | `cc1cebe33462acfa9237c2eb73ad45b9` | `.v01` |
| `build/hookx/s2_ap_hook_g3.bin` (13788 B) | `d99fa764addf52fce8c375c45c1a05fe` | `/data/local/tmp/s2_ap_hook.bin` (assumed same; not re-read) |
| `build/autostart/persist.sh` | `df9e018acb3c7ba6a9da4713f8be9ae4` | `/cache/upgrade_test/persist.sh` + `odji/autostart/` |
| `build/autostart/bringup_on.sh` | `9974560a52bd3abe48000a6e0d524fed` | `odji/autostart/` |
| `build/autostart/start_rx.sh` | `4b29b598cc065395f3470e266eb55540` | `odji/autostart/` |
| `build/autostart/versao.sh` | `a16456796b9f08594c4be45e4076240c` | `odji/autostart/` |
| `build/autostart/watchdog.sh` | `3282f3c1c3fe7485e8ed2b8432b12567` | `odji/autostart/` |
| `build/mods3x/build/mod_sdr_view.so` | `e38b44edee878284ef218abf98fd42fd` | `odji/ui/mods/` |

Baseline sources of v0.2 (for diffing v0.3): `versoes/2026-12-11e_v0.2_linha_a_linha/{fpv.c,fpv.h,s2_sdr_daemon.c}`
and git tag `v0.2.0`.
