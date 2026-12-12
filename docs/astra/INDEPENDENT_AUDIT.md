# Astra | Independent audit of native analog reception

12 December 2026 · baseline `5e85f86` · Goggles 3 build 38460 · offline only

**Keep the internal receiver. Review field timing and long-run colour before making the radio faster.** Two replays show that the decoder can place lines in the next field while the picture process still treats it as the previous one. A separate synthetic test broke colour indexing after 18 min 38 s of continuous decoder time. Neither finding requires a hardware change to investigate.

## Decisions for the owner

| Question | Finding |
|---|---|
| 1. What works? | The owner saw smooth colour PAL on F4 with v0.2. The project has internal acquisition, gain control, scan, native menu integration, automatic start and incremental display. This is one unit, camera and firmware. v0.3 signal-on acceptance remains open. |
| 2. What was reproduced? | Hook build priority, capture timing, PAL decoder regression, weak-signal tradeoff and memory-index failure below. Device history remains historical. |
| 3. What is unsupported? | Full NTSC colour, every field reaching the screen, 7 ms total delay, universal tuning offset, exact cause of pauses, sustained thermal margin and superiority to Visor. |
| 4. What was missed? | Clock width, missing field boundaries, optimistic stall simulation, multiple meanings of loss, stale colour and inaccurate UI state. |
| 5–6. Hardware and software limits | Samples absent at the selected tap are irrecoverable downstream. The capture format, command gaps, record size, queue policy and display schedule are design choices. See [architecture](ARCHITECTURE_REVIEW.md). |
| 7–8. Is it optimal? | No optimality proof. Retain phase transport as control. Compare field-clock publication, bounded record processing, signal confidence, then alternate display paths. See [opportunities](TECHNICAL_OPPORTUNITIES.md). |
| 9. Ceiling | 10.4 decimal MB/s corresponds to about 34 PAL field-equivalents/s during a command. With 12–17% missing at source and all remaining samples delivered, 41.5–44 equivalents/s. Neither figure counts intact fields. No measured optical ceiling. |
| 10. What next? | [Roadmap](RESEARCH_ROADMAP.md) starts with reproducible offline tests. No receiver changes authorized by this report. |
| 11. Starting over | Capture source time, a row identity, quality and display receipt together from day one. Keep paired raw and compressed clips and a stock digital baseline. Prove a replayable monochrome path and optical timing first, then colour, UI and persistence. |

## Scope and provenance

The starting tree was clean. All six local commits were inspected. `d36a250` imports 1,002 files at v0.1.0, `29d7ee4` adds band drawing and watchdog at v0.2.0, `2d9ecad` adds the delay estimate, `0ed6863` changes picture and boot behaviour, `519ed6d` adds analysis scripts and `5e85f86` adds the handoff. History before import is recoverable only in part from snapshots and the diary. Git integrity check passed.

Inventory covered 1,052 tracked files and 56 project Markdown files outside the unrelated editor. The review used the plans, version notes, backup analyses, safety and recovery notes, framework and SDR docs, [lab diary](../../resultados/casa2/placar.md), [experiments](../EXPERIMENTS.md), [failures](../FAILED_ATTEMPTS.md), [hypotheses](../HYPOTHESES.md) and [previous analysis](../analysis/2026-12-12_fable_analysis.md). Implementation checks concentrated on the active path and its predecessors. Inventory does not imply disassembly of every binary or validation of every old experiment. Public and private trees differ in 70 shared files under build, tools, versions, docs and results, including sanitized logs and regenerated images. Use Git for source and the private tree for inputs. No physical device access, backup restore, new firmware extraction or implementation edits.

**Identity checks against [ARTIFACTS](../ARTIFACTS.md).** All ten listed public binary/script MD5s matched. Both centred captures, band dump and UART log matched SHA-256. The private AP ITCM file had the expected 319,488 bytes but SHA-256 prefix `dd1d8a3252e83b98` instead of `dd0d4ee153c84097`, independently checked with shasum and OpenSSL. It contains the gain-related string cited in F-21. Its build identity remains unresolved. A string or absent literal cannot locate the decision logic. Preserve both records of provenance. No inference about tampering.

The tracked M7 ELF shows `movs r2,#30` in `odji_omc_hook+0x4c`. Converting the ELF to raw bytes matched the tracked binary. Isolated rebuild with GCC 16.2.0 and the flags from [build.sh](../../build/hookx/build.sh) matched byte for byte with priority 0x1e. Default 0x1a produced MD5 prefix `e9f7851f` instead of `d99fa764`. This resolves CURRENT_STATE §5.7 for Git only. The installed copy was not read.

## A. Loss accounting from original headers

A and B mean private `rec3/centro/f8rec_bw4_a2e.rec` and `f8rec_bw4_a2e_b.rec`. Each contains 512 complete 65,536-byte records. Read little-endian 16-word headers, verify magic, sequence, payload length, no rearm and final consumed count. Define T = sum of words 3 + 2 + 12 + 14 in sample periods. Payload is sum of word 3. For these traces final word 8 equals final word 10 minus payload. Use it for discarded produced samples. The remainder is inferred missing writer time. The independent elapsed check uses adjacent unsigned cycle differences at the assumed 624 MHz. The first header already has data, so the spans differ by endpoints.

| Take | T ms | Cycle span ms | Payload % | Discard % | Writer deficit % | Longest header interval ms |
|---|---:|---:|---:|---:|---:|---:|
| A | 2890.78 | 2887.22 | 75.50 | 8.00 | 16.50 | 26.27 |
| B | 3443.53 | 3439.62 | 63.38 | 21.46 | 15.16 | 293.11 |
| a2c_b | 3623.05 | 3618.93 | 60.24 | 29.03 | 10.74 | 700.64 |
| a2c_d1 | 2937.79 | 2934.20 | 74.29 | 8.11 | 17.60 | 18.41 |
| a2c_d2 | 2915.05 | 2912.09 | 74.87 | 9.22 | 15.92 | 30.99 |

F-24's 8.21% and 16.29% reproduce as header categories. [Hook](../../build/hookx/s2_ap_hook.c#L1134) folds pauses inside discarded spans into word 2. At sequence 196 in A, 345,223 skipped minus 253,064 added to word 8 leaves 92,159 periods. This explains the reclassification. These are producer estimates from a wrapping pointer and cycle model. A long header interval alone cannot identify the blocking task. Exclude the incomplete tail of a2f_b (37 full records plus 16 KiB).

For another view, insert word 2 before each payload and the two pauses at the reported offsets. Split into complete 307,200-period windows, sweeping origin 0–19 ms in 1 ms steps. Only **0.7–6.3%** of windows in A and **0.6–4.1%** in B contained at least 95% fresh samples. This is a gap distribution test. Window edges are not locked to vertical sync and blanking counts too.

[sim.py](../../tools/an_2026-12-12/sim.py) at 13.36 MSPS predicts current delivery 74.91% A, 75.91% B and 78.82% a2c_b. It replaces skips above 500,000 with 40,000, removing 15.86% of B's timeline and 21.19% of a2c_b. It also merges close events, assumes constant service and omits USB backpressure. Its 80.97% A and 82.07% B with small parts describe a conditional model. Do not use those as expected field rates.

## B. Replayed decoder and picture schedule

Isolated copies under macOS, Apple clang 21, Zig 0.17.1, Python 3.12.14, NumPy 2.5.5 and SciPy 1.18.1. The [host regression](../../build/fstream/test.sh) and sanitizer suite exited 0. MID/HIGH/LOW 0.973/0.877/0.618, four matching chunk hashes, eight pairs with zero wrong signs, F8 bars 2° worst hue, phase/IQ correlation 0.977. Some checks only print results. Robustness PASS permits no lock and 180° hue at −5.2 MHz. It tests safe execution. Separate clean A runs at chunk sizes 1, 7, 1024, 4096 and 65536 gave identical field MD5 `893739cf281d408045dc5eb87fb4cca6`.

Use the AGENTS stream flags with absolute recording paths and separate temporary FPV_ROWS and FPV_SF outputs. Add **FPV_POST=4 FPV_SAT=1** for v0.3. For the v0.2 approximation use **FPV_TUNE_V02=1 FPV_POST=3 FPV_SAT=1.3**. The host defaults to post 3. E-44 also changes directory with a relative input path and uses a different reference. The host writes whole 640×288 fields at fixed white level. The daemon draws 640×360 bands and updates white periodically.

| First to last accepted vertical sync | A | B |
|---|---:|---:|
| Span ms / sync events | 2860 / 94 | 3359.97 / 90 |
| p95 / max interval ms | 60 / 80 | 80 / 360 |
| Good active row writes | 31,108 | 30,192 |
| Unique slots by estimated source field | 75.53% | 62.40% |
| Unique slots grouped by detected sync | 54.18% | 42.90% |
| Model writes replaced before first draw | 8,042 | 8,860 |

Count good rows 21–308 between successive callbacks (left open, right closed). For the source estimate group by row and nearest integer to (t_end/983.04 − row − anchor)/312.5. Anchor is the first placed good line's t_end/983.04 minus row. Denominator is 288 × elapsed seconds × 50. Grouping by detected sync instead yields 22,315 and 20,758 distinct slots. [Host percentage](../../build/fstream/fpv_host.c#L76) uses input bytes including headers, omits missing time and counts repeated writes. F-38's 97.9% can coexist with these results.

**Offline counterfactual.** Replay [band_draw](../../build/fpvd/s2_sdr_daemon.c#L1462) with instantaneous processing, locked start and no overload. Keep the latest pending timestamp per good active row. For canvas y use a = 21 + clamp(floor((y+0.5) × 288/360 − 0.5), 0, 286). Advance when at least 12 more rows satisfy a+3 ≤ current row. Consume pending a and a+1 on first use. Finish the tail and reset at detected sync. Count replacement of an unused pending timestamp. Ignore unplaced backfills. A consumed 22,855 with 211 pending, B 21,093 with 239 pending. The totals reconcile with the table.

Also finishing and resetting before a non-sync drop of over 100 lines between placed rows reduced replacements to 0 and 121. Simulated p95 input-time wait among consumed rows fell from 21.824/21.440 ms to 0.704 ms in both. **B maximum worsened from 43.46 to 302.72 ms.** The samples being compared change. A held row can now surface after a long gap. This heuristic fails the no-regression rule. Test clock validation and expiry together. No panel timings were measured.

## C. Weak signal

Replayed both complete takes with [mknoise](../../tools/an_2026-12-12/mknoise.py) seed 1. Each reference is its own clean v0.2 approximation. [nscore](../../tools/an_2026-12-12/nscore.py) compares against a temporal median after ten fields and skips six output fields. [csat](../../tools/an_2026-12-12/csat.py) projects colour onto the reference above chroma magnitude 8 and measures residual on the rest.

| Take / added-noise CNR | Luma PSNR dB, v0.2 → v0.3 | False colour RMS, v0.2 → v0.3 |
|---|---:|---:|
| A clean | 25.7 → 25.7 | 3.0 → 4.8 |
| A 9 dB | 21.6 → 23.5 | 3.2 → 8.4 |
| A 5 dB | 17.1 → 19.3 | 3.8 → 14.7 |
| B clean | 23.4 → 23.4 | 3.4 → 5.1 |
| B 9 dB | 20.7 → 22.1 | 3.2 → 8.0 |
| B 5 dB | 16.7 → 18.5 | 3.6 → 12.9 |

At 5 dB, absolute luma errors over 48 fell from 13.26% to 4.99% A and 14.22% to 6.10% B. Projection rose from 0.01 to 0.38/0.39. Lock counts fell 31→30 of 94 and 46→42 of 91. The model reconstructs unit amplitude from already quantized phase, adds filtered complex noise and preserves existing gaps and gain metadata. It cannot measure range, moving-edge lag, actual hue, multipath or AGC response. Two takes of one scene are weak evidence for generalization.

## D. Reproducible long-run defect

[fpv_row_color](../../build/fstream/fpv.c#L334) checks 64-bit ring bounds but converts absolute sample positions to signed int before masking. At 1.92 million samples/s the boundary is 2³¹ / 1,920,000 = 1118.48 s. A partial reset keeps absolute time. Full reset restarts it.

Isolated test with zeroed static fpv_t, c_r[i] = i modulo 53, all other planes zero. For k = 0, 1, 2, 3 set n = 1024 + k × 2³⁰ in 64 bits. Zero the row, set c_pend to 1, c_t0 to 8n and ch_count to n+256. Call fpv_row_color. All offsets map to identical ring slots. All returned success. With clang -O3 -ffast-math, burst real changed from 30 to 9.5 and first chroma sample from 36.584 to 5.408 at k=2. With -O1 -fsanitize=undefined,float-cast-overflow the casts at lines 354, 359, 364 and additions at 355, 361, 365 failed. The tracked AArch64 executable contains 32-bit fcvtzs at 0x101394c, 0x10139a4 and 0x1013a20. This confirms a numeric fault. Its visible onset and relationship to any historical outage are unknown.
