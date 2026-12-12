# Astra | Research roadmap for review

**Decision requested for the next phase only.** Start with R1–R4 on the Mac. Keep v0.2 as the owner-approved control and v0.3 as the candidate. Reserve new version numbers for reviewed builds. The previous v0.4 CPU and v0.5 radio plan depends on the tests below. No implementation or device step has started.

The [audit](INDEPENDENT_AUDIT.md) gives measured baselines, the [architecture](ARCHITECTURE_REVIEW.md) gives budgets and the [opportunities](TECHNICAL_OPPORTUNITIES.md) give source evidence. Thresholds here are proposed decision rules, not measured capabilities. A negative result is useful if it eliminates an option.

## Rules for comparison

- Preserve raw inputs privately. Record build hashes, flags, tool versions, standard, tuning, gain, input digest, seeds and clock units. Resolve the AP dump discrepancy against an existing independent manifest before relying on its build identity. If none exists keep it unverified.
- Separate produced, delivered, placed, published and optically visible rows. Track generation, source time and age per active row. Report p50/p95/p99, worst gap, blank time, expired rows, duplicate rows and useful updates per second. Count missing output as missing. Never compute latency solely over the successful subset.
- Keep AGENTS regression floors, chunk identity, sanitizer checks, colour sign and hue gates. Compare against the same scene and coverage. A speed gain cannot buy a picture or stability regression. Retain the control when results conflict. Repeat paired tests in alternating order, report per-clip differences and bootstrap whole clips or runs rather than correlated pixels. Two short takes justify screening only.
- All device work below is conditional on separate owner review of exact commands, touched files and undo for each new step. Keep receiver-only operation. No flight, protected storage changes, stock service interruption, firmware replacement or transmission by the goggles. Drone state is listed for planning. Any persistent proposal also requires the private backup check. No test here depends on persistent changes.

## R1 · Long-run correctness — offline, first

**Question and value.** Can identical rows survive any clock origin? Audit D shows a reproducible colour failure. This can invalidate every long-duration performance result.

**Test.** Use clang sanitizers, the existing host library and a 64-bit interpolation reference. Replay the synthetic ring at 0, 1118, 1119, 3600 and 7200 seconds and adjacent wrap offsets. Exercise partial and full resets, epoch changes, delayed chroma and empty rings. Include realistic fractional positions and compare optimized and checked builds. Inspect AArch64 conversions.

**Gate and effect.** Zero sanitizer errors, identical valid flags and identical output for integral ring translations of the same exactly representable coordinates. Check fractional cases against a reference within one output code. Preserve throughput and clean hashes. This tests reliability. A reset during the run can hide the fault.

## R2 · Does display wait for a missing vertical pulse? — offline, first

**Why.** Audit B gives 8,042 and 8,860 model replacements. Reducing stale rows could improve motion without a single extra radio byte.

**Test.** Use FPV_ROWS traces A/B, timestamped synthetic moving bars, deliberate missing sync, false pulses, partial lines, gaps up to one second and standard changes. Compare current scheduling, source-clock validation and dirty bands using the same row stream. Track pending generations through actual blit footprints. Measure initial lock separately. Include real worker backlog in a second pass. Withhold one tuning sweep and an independent moving scene from tuning.

**Gate and effect.** At least halve replaced-before-draw counts on both A and B. Reduce p95 first-use wait below 5 ms in the no-backlog model. No worse worst-case age, stale revival, duplicate boundary or wrong-field placement. Count expired data separately. The simple wrap heuristic fails the maximum-age gate. If validated predictions fail on held-out data, prioritize explicit row freshness over synthetic field boundaries.

## R3 · Can clocks and transport account for every sample? — offline

**Why.** Header residuals, logging-dependent resets and a possible final-read race confound attribution. A reliable ledger separates acquisition loss from decoder loss.

**Test.** Parse only complete records. Use synthetic known counters spanning 32-bit rollover, rearm, short reads, truncation and arbitrary chunk boundaries. Split A and B at every record boundary in a replay model. Inject a pause before, inside and after the split. Compare continuous and split row times. Enumerate reader publication interleavings including completion between the two consumer loads. Compare logging on/off and bw4/bw5 unit conversions.

**Gate and effect.** Exact payload accounting or explicit error for every truncated transfer. No silent tail loss, false resets or duplicate gaps. Synthetic reconstructed time within one input step for exact timestamps. Report uncertainty for quantized pause positions. No change in picture with diagnostic logging. Improves measurement confidence and may remove periodic disruption. Avoid circular validation against timestamps derived from the same estimator.

## R4 · What sets sustained delivery? — model first

**Why.** The old simulator overpredicts B by 12.53 percentage points. Before spending M7 cycles, distinguish compute, sender waits and producer deficit. Test the firmware-scheduling hypothesis against receiver and host alternatives.

**Test.** Use all complete centre traces and original USB logs. Fit on A and part of the sweep. Hold out B, a2c_b and another short-stall take. Do not clamp skips. Simulate actual buffer ownership, sender service, interrupt jitter, command gaps and watermark events. Compare full admission, early admission with aggregation and a hypothetical 10% service gain one factor at a time. Sweep burst lengths and pause clustering. Bound several service distributions when headers cannot identify a single one.

**Gate and effect.** Predict baseline payload within 2 percentage points per held-out take, p95 interval within 1 ms and maximum within 10%. Prove zero overwrite and byte conservation under tested worst cases. Advance only if useful coverage gains ≥5 points without worse p95 age or control delay. Otherwise lengthen the trace before changing policy.

**Conditional measurement.** With approval, drone OFF then ON with fixed scene, compare synchronized existing producer progress, sender backlog, host read times and field counts across at least ten alternating runs per state. No device changes in this audit. Writer inactivity with drained queues weakens the host-backpressure explanation. Continued producer movement with blocked sends weakens an RF-stop explanation. No observation of a specific L1C task means its identity stays open.

## R5 · What is the best RF operating point? — offline then approved bench, drone ON

**Why.** Relative tuning is reproducible. Absolute offset, DC bias and bw5 benefit remain confounded. This determines whether a wider capture is worth pursuing.

**Test.** Start with existing raw centre sweeps. Compare sync tip, porch, white, estimated complex centre, clipping and phase spectrum at identical gain. Model filtered versus unfiltered 2:1 selection. Use independently characterized sources on at least two channels for later calibration, recording known frequency uncertainty. Compare modes on matched scenes and include every stall. Only consider a live alternate mode after its earlier hangs are understood and separately reviewed.

**Gate and effect.** Require residual offset repeatability within one tuning step across sources before applying a universal rule. A wider path must reduce paired error and improve measured detail with no lower fresh coverage, worse hue or longer stalls. Reject a benefit explained by gain or censoring. A second uncalibrated source alone cannot identify absolute error.

## R6 · Is amplitude or a second lane worth keeping? — offline

**Why.** Sparse peaks miss excursions. Dual snapshots contain real correlated data. The best achievable quality gain can be bounded before paying for packing or selection.

**Test.** Use the n0a2c and n0a36 raw layouts, a floating FM reference and emulated F8 with matched gaps. Score phase error by amplitude, peak bias, hue, sync, luma, clicks and consecutive bad lines. Compare confidence side data and paired branch strategies from the opportunities review. Exclude unpaired snapshots from diversity scoring. Require an independent dual-lane fade capture later if existing fades are insufficient, drone ON with approval.

**Gate and effect.** Require ≥20% fewer bad lines on held-out fades with no clean regression or branch-change impulse. Proceed only if measured compute and transport fit R4 budgets with margin. Reject packed I/Q if even the floating reference fails to help. Unknown physical lane mapping and switching discontinuities are the main risks.

## R7 · Does v0.3 preserve correct moving colour? — offline then approved viewing, drone ON

**Why.** Higher PSNR coexists with worse grey contamination. PAL success does not validate NTSC. This is the release gate for picture changes.

**Test.** Compare actual tagged and candidate builds with matched display levels, then separately compare launch defaults. Use at least five noise seeds per clip, moving bars, grey ramps, motion reversals, natural fades and held gaps. Vary filter, gate, chroma averaging, gain compensation and saturation independently. Test known PAL and NTSC timing and hue fixtures. Later alternate near/far owner viewing with matched source, channel and gain logs. No external receiver is required.

**Gate and effect.** Retain ≥1 dB paired weak-signal luma benefit without worse bad pixels, grey RMS, colour lock, hue or moving-edge lag. Require ≤3° synthetic hue error and zero wrong signs. Validate standard-specific active rows and no carryover after a switch. If colour fails, evaluate the brightness filter separately. Current evidence fails the grey criterion. Do not label v0.3 accepted or claim live NTSC colour.

## R8 · Where is A55 headroom? — offline then approved profiling, drone OFF for replay

**Why.** At 12.8 MSPS a serial stage has 78.1 ns/sample. Existing split workers can stall despite low average CPU. Establish the bottleneck before changing arithmetic.

**Test.** Use captured input paced at 10.4, 12.8 and 15.36 MSPS with original burst jitter, plus noise-only and lock transitions. Profile per-worker CPU, blocked time, queue age, chroma expiry reasons, memory traffic, resident pages, frequency and available thermal readings over cold and warm 30-minute runs. Compare one change at a time against the same trace. Include setup and stock UI load. Mac timings rank candidates only.

**Gate and effect.** At 12.8 MSPS require no growing queues, silent chroma loss or draw loss, p99 colour retrieval below 17 ms and ≥15% busiest-worker time margin. Require stable last-ten-minute service relative to first steady ten within 5%, no thermal warnings and no regression in R1/R2/R7. If the control passes, defer arithmetic rewrites. Avoid pinning or priority changes without evidence of scheduler stalls.

## R9 · What delay reaches the eye? — approved optical bench, drone ON

**Why.** Published counters end before light emission. A dedicated plane is useful only if the current path adds material delay.

**Test.** Film a coded changing target and the eyepiece simultaneously on one high-speed timebase at ≥240 fps. Calibrate observer rolling shutter and match vertical positions. Vary target phase, score top/middle/bottom separately, collect ≥200 transitions per condition and count missed transitions and freezes. Log stage timing alongside optical events when available. Repeat with the same camera and source for any comparison. Camera delay stays included unless independently measured. A separate synthetic display-only test uses drone OFF.

**Gate and effect.** Publish median, p95, p99, maximum, missed fraction and quantization (4.17 ms/frame at 240 fps). Require a repeatable improvement exceeding timing uncertainty with no worse tail, tearing, menu visibility or stock state. Increase capture rate for sub-frame claims. Explore a plane only after proving ownership, release and recovery offline. Otherwise retain bands.

## R10 · Can the receiver fail cleanly and preserve digital use? — offline first, drone OFF

**Why.** A fresh log, stock UI or version label can coexist with a failed receiver. Device recovery is constrained. Digital preservation is a release requirement.

**Test.** Model shell state transitions with mocks only. Cover missing binaries, stale logs, absent worker, flowing noise, frozen transfer, cumulative rearm, intentional idle, charger boot, competing restart, channel changes and command files above 16 KiB. Cross-check every menu frequency against launch and daemon tables. Separate display visibility, active version, receiver health and stock readiness. Later approved observations may compare stock service state, menu input, boot and clean return without establishing a transmitting link.

**Gate and effect.** All menu entries round-trip or explicitly report unavailable. No false active version, stale command or unintended recovery. Target ≤25 s recovery for a confirmed fault, zero false restarts in a one-hour mixed-state trial and ten clean transitions with stock services intact. A receive-only observation cannot certify a functional two-way digital link. Leave that claim open. Stop on any unexpected service, persistence or display change.

## Decision order

1. Review R1–R4 results before approving a new build. R1 is confirmed. R2 is a high-value model. R3–R4 protect against choosing the wrong bottleneck.
2. Run R5–R7 offline independently. Use R8 to decide whether a CPU change is a prerequisite for higher delivery. R9 establishes the optical baseline before replacing the display path.
3. Apply R10 to every candidate. Keep the last accepted build available. Revisit the architecture only when measured end-to-end gains survive these checks.
