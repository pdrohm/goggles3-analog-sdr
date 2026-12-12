# Astra | Technical opportunities and rejected shortcuts

Review of `5e85f86`. Evidence labels below distinguish replay, source review, historical observation and hypothesis. Experiment IDs link to the [roadmap](RESEARCH_ROADMAP.md). All changes are proposals.

## 1. Make current data useful sooner — R1, R2

**Replay and source.** [Clock-derived row numbering](../../build/fstream/fpv.c#L549) can wrap without an accepted vertical pulse. [Stream field completion](../../build/fstream/fpv.c#L1828) uses only that pulse. [Band publication](../../build/fpvd/s2_sdr_daemon.c#L1475) advances a one-way cursor. A valid new row behind the cursor can wait, then be replaced. This explains the [replay result](INDEPENDENT_AUDIT.md) without assuming a CPU stall. It also makes a two-field chroma history potentially much longer than 40 ms.

Compare two policies using the same callbacks. First, reset the cursor on a validated source-time field transition, allowing late vertical pulses to refine phase without triggering a second finish. Second, publish dirty bands with source timestamps independently of a sweep cursor. Reject duplicate and out-of-order generations. Expire old history on long gaps, channel changes and standard changes. A forced finish after extended silence can make an old picture look new. Record the oldest visible row as well as the newest. This has higher information value than a faster scaler.

**Numeric fault.** Preserve the interpolation fraction independently of ring position. Compare a 64-bit reference with rebasing to a local coordinate before conversion. Masking after out-of-range conversion is too late. Include the burst and porch indices. Do not reset the decoder every few minutes to conceal the problem. That would destroy lock and mask the failure in tests.

## 2. Identify where time disappears — R3, R4

**Source.** [Reader and burst loop](../../build/fpvd/s2_sdr_daemon.c#L1656) have three diagnostic hazards.

- The previous end timestamp is set inside the verbose log branch. Without verbose mode each command can reset tracking. The installed launch recipe requests verbose output. Changing logging changes the experiment.
- Loading write position before completion permits an interleaving where the reader publishes its final bytes and completion between those loads. An empty stale snapshot can terminate the loop without a length check. This is a possible tail loss, with no measured occurrence rate.
- Burst clock reconstruction assumes no outstanding writer pause. A skipped region can already include pause time. A decoder reset, explicit skip, writer pause, delayed USB read and expired colour row need distinct counters.

**Model.** Keep production time, service time and queue occupancy separate. A constant-rate consumer can look fast enough on average while missing deadlines between pauses. Simulate variable service with correlated slow intervals and realistic send completion. Include queue waits, record packing, command boundaries and time spent polling. Reproduce held-out long gaps before forecasting changes.

**Alternative transport.** Admit available parts earlier while keeping transfer aggregation separate. A smaller compute unit need not mean one USB request per part. At a 15/16 watermark only 8,192 slots remain, 0.533 ms at bw4. One part at 13.36 MSPS takes 0.613 ms. Whether early data is safe depends on when it is actually read. Prove safety under preemption. A record closed early must preserve continuous framing, command byte totals and gap positions. Unbounded streaming additionally needs bounded cancellation, clock wrap, retune and gain response. The active loop stops when sent reaches total. Zero length is not an existing endless mode.

The suggested 1.25 MiB extension would overlap the two live send buffers and invalidate power-of-two wrap in [the current layout](../../build/hookx/s2_ap_hook.c#L870). Reject it as drawn. A four-byte producer could double local sample capacity for the same byte footprint. It would not halve all work. The separate historical producer has no established equivalence in signal, clock or safe ownership.

## 3. Preserve information before FM reduction — R5, R6

**Original snapshot evidence.** In private rec3/n0a2c, skip the historical 0xA0000-byte prefix, interpret consecutive little-endian signed 16-bit I,Q,I,Q groups. Each single mask 04 and 08 had zero nonzero second-lane components in 2,686,976 over eight captures. Dual 0c had 13,394,251 nonzero of 13,434,880 over 40 captures. Median normalized magnitude of mean x times conjugate y was 0.967, versus 0.845 in n0a36 dual. This supports simultaneous correlated lanes in this snapshot format. It establishes neither branch independence during fades nor current stream wiring. Do not use that historical offset for live F8.

**Peak bias.** In 160 full 8,192-step blocks from mask 04 at n0a2c, 69 had a component magnitude ≥1900. The [one-in-64 estimator](../../build/hookx/s2_ap_hook.c#L985) missed 56 of those. Only two blocks showed six-bit wrap in the emulation. An excursion need not be clipping. Count true phase errors and downstream damage before changing gain response.

**Competing designs.** Keep F8 as control. A sparse quality side channel could retain local amplitude confidence for phase dropouts and sync weighting. One byte per 64 steps adds 0.24 MB/s before packing. It cannot reconstruct lost I/Q. A packed complex stream permits host DC correction, branch analysis and more accurate angle estimation but needs sustained rate and deadlines from [the transport budget](ARCHITECTURE_REVIEW.md). Compare a floating conjugate-product phase reference, exact quantized F8, confidence-weighted F8 and packed I/Q on identical raw samples. Score clipped peaks, sync-tip loss, hue and edge quality across gain states. Separate the quality value of extra information from feasibility on the M7.

**Diversity.** Compare best fixed branch, oracle selection over short windows, causal selection with hysteresis, and phase-aligned combining offline. An oracle gives the maximum gain possible from selection for that metric. Switching phase origin can create an artificial discriminator spike. A common fade or saturated second branch provides little value. Require paired fades before budgeting live computation.

**bw5.** Older full-rate and decimated files cannot share one clock model. On f8rec_bw5dec_a2c.rec, 1,024 × 32,704 payload samples, nominal header categories were 46.06% payload, 28.33% skips and 25.61% explicit pauses. Rearm time can be in skips. This undermines extrapolation from the reported 2.6–2.8% on other captures. The historical 1.2% bad-pixel result used a weaker 4.5% baseline. Centred bw4 already approached 1.3–1.4% in other takes. Match tuning, scene and missing time before inferring a bandwidth advantage.

## 4. Keep colour credible — R7

A stable reference median rewards temporal smoothing in a stationary picture. A uniform grey card, moving colour edge, colour bars at several luminances and short fades test four different errors. Compare confidence and motion weighting separately from saturation and brightness compensation. Measure hue only where saturation warrants it. Penalize grey contamination, edge trails, wrong PAL alternation, lock time and held rows. Retain a monochrome fallback if burst confidence fails. In NTSC mode test actual 262.5-line geometry, active crop, burst frequency and absence of PAL phase alternation against [ITU-R BT.1700](https://www.itu.int/rec/R-REC-BT.1700/en). Automatic line-rate selection solves only the first step.

## 5. Optimize measured bottlenecks — R8, R9

Use per-worker service time, blocked time, wakeup intervals and memory traffic. A roughly 4.2 kB row copied once per PAL line at full rate implies about 66 MB/s of payload per copy. Passing a slot reference can remove copies only if the producer cannot reuse it before colour and picture finish. Bound outstanding ownership. Compare running burst sums with periodic full refresh against fast drift and reacquisition. Compare fixed-point NEON filtering with the existing floating vector path across near-black, white clipping, coefficient extremes and hysteresis. Quantization errors can move sync thresholds. A faster average with longer tail stalls fails.

**Direct rendering evidence.** The local [Shramko handoff at accec395](https://github.com/AndriiShramko/shramko-analog-fpv-link/blob/accec395e75c9e3efdf5d5228585d2cb6724f1f8/wip/stream-lanes/FINDINGS-hw-2026-12-08.md) reports synthetic tmpfs row replay at p99 1.04 ms, and a separate VIDEO0 test with 908 pushes and 907 pops in 20 s. It also reports tearing, a crash on exit, cadence near 20 ms, GUI occlusion and retained plane order. These are external experiments. They show a possible path and real integration costs. They do not demonstrate lower optical delay here.

Compare the current band path with immutable strips or generation-checked snapshots before exploring a dedicated plane. In row mode the view does not validate the generation again after copying. Host view and display-hook tests passed. The old shared-canvas test saw 257/300 frames and zero torn frames, but uses a different consistency protocol. Under [Linux DMA-BUF semantics](https://docs.kernel.org/driver-api/dma-buf.html), cache synchronization alone cannot prove that a display buffer is free. Require evidence of ownership and completion. A direct plane may cost an extra refresh if it queues whole frames. No experiment may displace the stock display service.

## 6. Make operational state observable — R10

| Evidence | Failure that current indicators can miss |
|---|---|
| [Watchdog](../../build/autostart/watchdog.sh#L15) checks log age only with a running process and has a 90 s retry guard | Crashed daemon, fresh noise logs during loss of sensitivity, or idle mistaken for failure. A freeze recovery in 52 s is a single fault test. |
| [Hook](../../build/hookx/s2_ap_hook.c#L1166) writes cumulative rearm count per command | Three nonzero headers can signify one event. A full stop produces no headers. Use deltas and independent progress deadlines. |
| [Launcher](../../build/autostart/start_rx.sh#L11) writes active version before process confirmation. [Switcher](../../build/autostart/versao.sh#L6) uses original arguments | Missing version can launch old code under a new label. A switched channel may revert. Mid-command termination remains unverified. |
| [Menu](../../build/mods3x/mods/menu-inject/menu_inject.c#L598) and boot label daemon D frequencies as L | First three below daemon mapping, fourth outside centre-correction range. Duplicate frequency lookup may change band labels. |
| Menu appends commands. [Daemon](../../build/fpvd/s2_sdr_daemon.c#L2294) repeatedly reads only the first 16,383 bytes and initializes from a smaller window | A long session can ignore new commands or replay old ones after restart. Full bring-up truncation can hide it. |
| Receiver, boot, UI visibility and digital state have separate lifetimes | A visible stock menu, successful script exit or hidden analog image cannot certify stock digital readiness. |

## Disposition of earlier failures

[Earlier attempts](../FAILED_ATTEMPTS.md) remain valuable negative controls. X-01/02/03/04 and X-35–38 offer no useful new evidence within scope. X-05–12 ruled out specific input conditions, weak single-tap corrections and slow acquisition paths. Reopen only the paired raw tests above. X-13–22 exclude the tested queues, priorities, stalls and controls. They do not isolate which firmware task causes a gap. X-23–34 constrain impulse removal, filtering, tuning, command length and interlace on that scene. Keep those controls fixed until new motion or paired RF data changes the result. X-39–42 improved tests, startup and painting but have incomplete live coverage. X-43–44 concern publication and session handling. No upstream contact or device procedure is part of this review.
