# Astra R1–R4 | Offline results, 12 December 2026

Baseline `4c883ee` and [decision rules](RESEARCH_ROADMAP.md). One source correction is ready. **Keep the current radio and rendering path for now.** The highest-value follow-up is a separate clock-bridge correction with explicit tests for missing time. The remaining gaps affect row timing and therefore the interpretation of a display change.

## Reproduction

[check.sh](../../tools/astra/check.sh) builds in a temporary directory and removes its outputs on exit. With no arguments it runs 14 Python unit tests, the sanitized colour regression and synthetic bridge diagnostics. With the private centre directory it also rebuilds the host, runs five row and timing replays and processes every bw4 sweep file under three radio scenarios. Use Bash, clang and Python 3.10+ on the Mac. No external Python packages are needed for this runner.

```sh
tools/astra/check.sh
tools/astra/check.sh ../drone/resultados/casa2/rec3/centro
```

The clock tool reports known discrepancies as measurements. A successful exit is not a pass for every roadmap gate. The historical decoder suites require the private environment and were run separately on isolated copies. Do not use packaged v0.3 binaries to test the source correction. No device, hook, daemon, menu or boot script was changed.

## R1 · Long-running colour — corrected in source

[fpv_row_color](../../build/fstream/fpv.c#L351) retains absolute ring freshness checks, including the asynchronous post-read check. It subtracts complete 32,768-sample turns before converting burst, porch and interpolation positions to signed integers. The sample fraction and index wrap are preserved. The rebuilt AArch64 daemon links statically and uses a 64-bit conversion and ring-aligned mask before local indexing.

[Regression](../../build/fstream/test_chroma_clock.c) failed against the previous code. It now passes with address, undefined behaviour and float-cast sanitizers and with fast math. It compares 1,038 translated lines including fractional positions around 2³¹ and 2³², 0/1118/1119/3600/7200 s offsets, both reader modes, old epochs and expired or unavailable samples. These are shifted clocks, not a two-hour hardware run.

Full test.sh and robust.sh passed. MID/HIGH/LOW 0.973/0.877/0.618, four equal chunk hashes, eight pairs, zero sign errors, 2° worst F8 bar hue and IQ/phase correlation 0.977. The existing −5.2 MHz synthetic no-lock case remains. On A/B the row traces and 101,744,640 RGB bytes matched the old source. A and B are the two a2e inputs identified in [the audit](INDEPENDENT_AUDIT.md). A55 throughput and temperature remain unmeasured.

## R2 · Rows replaced before drawing — model only

[bands.py](../../tools/astra/bands.py) compares the live one-way cursor model, a 100-line wrap, and an estimated source field from row end time minus line position. The clock model uses a ±3-line tolerance and deduplicates matching sync. A conflicting sync resets the anchor. The expiry variant counts pending writes older than 20 ms at first use separately. This threshold is one PAL field, chosen for screening. All times below are source-clock milliseconds from write to first use by a simulated blit.

| Take | Good writes | Current replaced | Current p95 | Clock + expiry replaced / expired | New p95 / max |
|---|---:|---:|---:|---:|---:|
| A | 31,108 | 8,042 | 21.824 | 0 / 6 | 0.704 / 10.048 |
| B | 30,192 | 8,860 | 21.440 | 0 / 5 | 0.704 / 14.656 |
| a2c_d1 | 30,823 | 8,134 | 21.008 | 0 / 0 | 0.704 / 14.720 |
| a2c_d2 | 30,988 | 6,400 | 6.336 | 0 / 9 | 0.704 / 14.720 |
| a2d_b | 31,266 | 8,621 | 20.672 | 0 / 9 | 0.704 / 10.944 |

Clock alone let B reach 290.109 ms. Expiry removes old writes from the reported wait distribution. That does not erase old pixels on a display. Two B sync conflicts remain. This model starts locked, ignores pending backfill and has no real CPU queue, moving-scene truth or display feedback. The clock is derived from decoder rows, so placement accuracy is not independently proven. No live change or end-to-end gain follows.

## R3 · Does reconstructed time agree? — no

[clocks.c](../../tools/astra/clocks.c) uses the actual F8 parser. The synthetic 15 ms gap crosses the unsigned cycle wrap and correctly advances 230,400 steps. At header processing a known 4,096-step initial skip adds 4,096 excess steps. A 6 ms pause inside the new record adds 92,160 excess steps before the pause marker is even consumed. Doubling producer units as in bw5 with 2,048 output samples of lag subtracts 2,048 steps incorrectly. These are separate fixtures. Pending resync can change downstream outcomes.

Every record boundary is tested independently from a copy of continuous decoder state. The tool compares a command split to contiguous feed, then inserts 15 ms in the completion timestamp on both branches. The reference also marks the added hole in word 2 and continues normally. The trial relies on the command bridge. The final emitted row in the next record can differ between branches. Its timestamp difference is a diagnostic, not the delay of the same pixel.

| 511 splits per take | A | B |
|---|---:|---:|
| Adjacent header residual beyond ±1 ms | 99 | 75 |
| Artificial zero-gap split resets | 149 | 141 |
| 15 ms split resets | 0 | 0 |
| 15 ms final row timestamp differs by >1 ms | 202 | 196 |
| 15 ms final field-row index differs | 43 | 45 |

A zero-gap split is a stress case. The real command gaps were not recorded in these single-command files. A negative inferred delta can wrap to a large unsigned value and cause a reset. A short file failed explicitly after 37 complete records. Captured-clock analysis accepts full-size bw4 without rearm only.

The reader model enumerates six legal orders for two sequentially consistent stores and two loads. Reading position before completion gives one stale-tail order. Reading completion first gives zero in that model. This is not a measured probability. Source inspection also confirms that disabling verbose mode bypasses the previous-end update, causing repeated reset instead of bridging. A real daemon scheduling or logging A/B test was not performed.

## R4 · Preserve long stalls — better fit, conditional only

[radio.py](../../tools/astra/radio.py) keeps word 2 in full and separates discarded samples using word 8. A pause buried in a discard is placed at its midpoint because the internal timestamp is missing. Explicit pauses retain their offsets. A cycle interval over 20 ms with more than one ring discarded is treated as a service interruption until one nominal record time before completion. This assumes a cause for replay only. The model applies interruptions at admission, uses two serially drained send slots, 2.7 ms per full transfer and 13.36 MSPS processing. It counts completed payload at the radio before trace end. No extra command delay or internal preemption is simulated.

| Payload share % | Measured | Legacy | Replay | Early, guarded | 10% faster alone |
|---|---:|---:|---:|---:|---:|
| A | 75.50 | 74.91 | 74.46 | 78.72 | 81.25 |
| B | 63.38 | 75.91 | 63.75 | 68.89 | 69.44 |
| a2c_b | 60.24 | 78.82 | 62.00 | 65.14 | 67.88 |

Across 12 complete takes the unweighted mean absolute share error fell from 4.783 to 0.696 percentage points. Maximum error fell from 18.585 to 1.765 points. The truncated a2f_b prefix is reported with 16,384 omitted bytes and excluded from aggregates. The new replay uses actual long intervals, so this comparison measures reconstruction. Removing inferred stalls raises B to 75.51%. The a28_b maximum interval is 15% low and a2d_b p95 is 1.04 ms high. Timing gates fail.

At the proposed 15/16 watermark, 24 parts on A and 22 on B may be overwritten if the oldest slot is needed until the part finishes. Reserving one part's service time eliminates these warnings at nominal rate in this sweep. It cannot prevent whole laps during stalls. Guarded early delivery gains 2.79–5.98 points over replay, averaging 4.34. With a 4 ms transfer assumption A/B become 78.56/67.52%. An unconditional five-point gain and safe live operation remain unproven.
