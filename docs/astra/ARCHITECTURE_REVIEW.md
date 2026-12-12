# Astra | Architecture review

Baseline `5e85f86`. [Audit and replay methods](INDEPENDENT_AUDIT.md) · [Research decisions](RESEARCH_ROADMAP.md)

## The operating path

On the tested build, the host is a four-core Cortex-A55 system running native Linux/Android services. The radio is a separate USB device. Its Cortex-M7 handles the existing receiver extension. The two processors have different clocks and memory. Stock discovery evidence is in [radio daemon analysis](../../goggles3-backup/analysis/2026-12-04/RE_RADIO_DAEMONS.md) and [hardware inventory](../ARCHITECTURE.md). A named DSP image establishes no callable video accelerator. No supported way to schedule a filter there, DMA ownership contract or measured transfer cost was found.

| Boundary | Actual representation and owner | Consequence |
|---|---|---|
| Antennas → receive front end | Selected chain, tuned and filtered complex baseband. F4 is the only owner source tested. | Unknown filter response, gain transients and image content affect inferred carrier position. |
| Receive DMA → M7 | bw4 uses 15.36 million time steps/s, 8 bytes each, 1 MiB circular store. | 122.88 MB/s into local memory. A lap takes 8.533 ms. A pointer alone cannot distinguish multiple laps. |
| M7 → USB | Peak-dependent shift, six bits per component, 4096-entry phase table, successive phase differences modulo 256. Two 64 KiB send buffers. | F8 preserves FM frequency cheaply. Absolute amplitude, branch correlation and DC centre are unavailable after conversion. |
| USB → host | Interface 10. 6 MiB per launch command, reader fills a linear shared allocation, feeds up to 64 KiB at once. | 96 standard records per request. Frequency changes and gain updates wait on the control loop. |
| Host decoder → picture | Decoder, chroma worker and picture worker plus reader. Shared frequency blocks and row descriptors with copied pixel arrays. | Workers overlap. Backlog can exceed available colour history even without queue overflow. |
| Picture → UI | 640×360 ARGB canvas in tmpfs, published in bands. View mod expands to 1920×1080 surfaces and requests redisplay. | A publish, redraw request, compositor latch and emitted light are four different events. |

## RF and sampling

The [daemon mapping](../../build/fpvd/s2_sdr_daemon.c#L307) for F4 computes 5800 − 3186 = 2614 (0xa36), or 2606 (0xa2e) under the eight-step correction. F-11's half-MHz convention needs an explicit rounding rule. A relative test is possible without knowing the transmitter. On complete bw4 records with words 2, 12 and 14 zero, take the argument of the mean unit phasor for signed F8 codes, scaled by 15.36/(2π) MHz.

| Sweep suffix | Records | Circular mean MHz |
|---|---:|---:|
| a2a_b | 342 | +1.489 |
| a2c_b | 338 | −0.521 |
| a2d_b | 339 | −1.508 |
| a2e_b | 339 | −2.527 |
| a2e | 347 | −2.513 |

The approximately −1 MHz/step trend supports relative tuning. The scene contributes FM deviation. All-record median peak was 1327.5 at a2e vs 76.5 at a36 with the same gain word. Neither an absolute oscillator error nor a calibrated antenna power follows. The diary's narrow usable band around ±5.2 MHz and I/Q centre jumps explain why tuning toward one edge may trade sync margin for less visible interference. Treat that bandwidth as a working model. A spectrum of an unknown source cannot separate transmitter, analog filtering and digital filtering.

At 15.36 MSPS one signed phase step spans 60 kHz per code with a principal interval of ±7.68 MHz. Close to a fade, phase is ill-conditioned. Even ideal downstream filters cannot invert a missing interval or uniquely unwrap arbitrary out-of-range steps. At bw5 the [alternate loop](../../build/hookx/s2_ap_hook.c#L966) takes every other complex sample before differencing. The 30.72 MSPS input gains no extra output Nyquist range. There is no explicit anti-alias stage in this loop. Folding depends on the upstream spectrum. Words 7 and 10 still count eight-byte input slots while word 3 counts decimated samples. Applying the bw4 age formula here doubles the lag contribution.

The [gain loop](../../build/fpvd/s2_sdr_daemon.c#L1593) sees sparse component peaks. One of 64 samples is inspected, and header shift describes the last part while peak describes the maximum over parts. Firmware gain state and software request may differ because the update sequence ignores individual write results. The live −50/−90 status is derived from field presence. It cannot be used as signal strength. Multiple selected antennas collapse to mask 04 on the stream path. The number of physical antennas mapped to each lane remains open.

## What sets the rate?

[System log](../../resultados/casa2/hookx_sysinfo.log) records CPUID 0x411fc272 and initial CCR 0x00040200. [Read bench](../../resultados/casa2/hookx_rdbench.log) records 217–219 ticks vs 65 for 16 passes in modes 0 and 1. This supports the cached read advantage. It does not isolate current cache-maintenance cost. The 624 MHz timing model allows 40.625 cycles per sample at full rate. A 4.9 ms record interval represents about 46.7 cycles/output including interference. The 4.990 ms median in A includes scheduling. It cannot identify pure instruction cost.

[Hook loop](../../build/hookx/s2_ap_hook.c#L1107) already processes at most 8,192 samples per inner step. Admission still needs 65,472 + 8 samples. Dropping starts above 98,304. The usable margin is 32,824 samples or 2.137 ms. Each record represents 4.2625 ms of signal. Waits for a free send buffer can continue polling the producer. Consequently a large producer advance between headers can coexist with a much smaller ring. The recorded gaps do not prove the RF front end shut down for their whole duration.

| Format at full bw4 | Decimal MB/s excluding headers | Decision |
|---|---:|---|
| Two complex int16 pairs | 122.88 | Current local stride. No comparable sustained host path. |
| One complex int16 pair | 61.44 | Local packing could reduce cache traffic. Still costly to transport. |
| One complex int8 pair | 30.72 | Above the successful short raw tests. |
| Packed 6+6 bit I/Q | 23.04 | Near observed burst rates. Little room for packing, stalls or framing. |
| F8 | 15.36 | 15.375 framed. Best evidenced live tradeoff so far. |

[USB log](../../resultados/casa2/usb_speed.log) includes 16,777,216 bytes in 684.2 ms, or 24.52 decimal MB/s. [CLI](../../build/hookx/s2_usb3_ctl.c#L389) prints 23.38 with an MB/s label using MiB. Other taps timed out or errored. USB enumeration speed is no throughput guarantee. [Early reader log](../../resultados/casa2/p3_stream_leitor.log) shows 10,755 kB/s with zero fields and 552 kB of backlog, a useful negative control.

[Daemon](../../build/fpvd/s2_sdr_daemon.c#L1640) reports bytes divided by time inside stream_burst. At 10.4 MB/s, 6 MiB takes 605 ms. With an additional 11–17 ms outside that window, payload fraction is about 65.8–66.4%, or 32.9–33.2 PAL equivalents/s. Even eliminating that entire gap cannot explain the difference from 75.5% A. Measure both boundaries over the same run. At 13.36 MSPS effective service the idealized bound is min(13.36/15.36, 1−pause fraction) before command overhead. At 12% pauses even average service is insufficient. Bursts and finite buffering only lower this bound.

## Signal processing and resources

[Decoder](../../build/fstream/fpv.c) takes linear phase differences directly. The half-band path decimates brightness to 7.68 MSPS. Noise on the back porch drives hysteresis between nominal 2.6 and 1.5 MHz filters. With a 52 µs active picture, 2.6 MHz implies roughly 135 sinusoidal cycles across the active line, 1.5 MHz about 78. These are time-bandwidth estimates, not measured resolution. Scaling cannot recreate detail.

Sync acquisition folds candidate line periods. Tracking carries row phase through gaps and checks vertical sync against field timing. The separate full-rate colour path preserves PAL's 4.43 MHz component above the brightness path's Nyquist limit. It compares a control band, tracks burst phase and drift, averages adjacent lines, then applies colour confidence, temporal smoothing and brightness compensation. Slow confidence decay can hide a change of scene. Motion and monochrome controls are essential.

The [standard reference](https://www.itu.int/rec/R-REC-BT.1700/en) separates composite systems. Code supports 312.5/262.5-line timing candidates but line 583 gates chroma on PAL. Stream field storage starts at 312 and lacks the snapshot path's NTSC geometry update. Native NTSC colour is unsupported in this path. Verify monochrome framing before adding a distinct burst model.

The [historical profile](../../resultados/casa2/placar.md#L308) measured 95.5 ns/sample on one A55 with colour. Budgets are 96.2 ns at 10.4 MSPS, 78.1 at 12.8 and 65.1 at 15.36. The original split is credible. The reported 62+32+48+24% equals 1.66 cores at one operating point. decode_pct measures wall time inside feed including blocking. The 90–93% noise run cannot be extrapolated to locked video. [Build flags](../../build/fpvd/build.sh) target A55 fast math for fpv.c and A53 for daemon code. Existing NEON means speedup must be measured per stage.

Tracked daemon BSS is 17,498,392 bytes, view BSS 947,640. These are virtual sizes. Add separate mappings for the reader (6 MiB + 4 KiB), worker state and canvas. Measure proportional resident memory to avoid counting shared pages per process. The 128-slot chroma queue and 512-row picture queue have different time horizons. 32,768 chroma samples at 1.92 MSPS last 17.07 ms, about 267 uninterrupted PAL rows, shorter than the 300-row draw threshold. Expired colour returns zero. The timeout counter alone misses this. No paired temperature, frequency, load and row-age history establishes sustained capacity.

## Timing and display

| Observation | Actual endpoints | Omission |
|---|---|---|
| A ring lag p50 3.487 ms, p90 4.698 | (word 7 − 10)/15360 at record completion | Producer pauses and USB queue. Oldest sample adds 4.2625 ms of signal in a contiguous record. Adding full compute time again can double count. |
| Historical lat_ms 4–10 | Feed timestamp of triggering row to band publication | Earlier backlog, older rows, RF and display |
| Historical age 1.7–3.6 ms | Latest canvas commit to end of view redisplay request | Different bands, ages ≥1 s filtered, no presentation acknowledgement |
| Optical delay | Unknown | Camera integration, scan position, electronics and pixel response |

A consistency check for A uses adjacent cycle deltas modulo 2³² divided by 40.625, minus change in producer lag, minus the new record's words 2+3+12+14. Dividing by 15,360 gives p5/p95 −2.538/+2.541 ms, with 99/511 outside ±1 ms. Pauses between consumption and producer head break the constant-rate approximation in [burst bridging](../../build/fstream/fpv.c#L1395). This tests a clock assumption, not actual boundary errors.

[View](../../build/mods3x/mods/sdr-view/sdr_view.c#L324) polls in row mode with 2 ms sleeps, copies changed bands across mapped surfaces, and may refresh a whole surface after an idle interval. A full canvas is 921,600 bytes. Full output writes are 8,294,400 bytes per surface, about 274 MB/s per surface at 33 full copies/s. Use actual changed rows × 3 × 1920 × 4 × surface count for measured traffic. The [panel specification](https://www.dji.com/goggles-3/specs) says up to 100 Hz. It does not establish the active refresh or queue depth. The previous 18–32 ms sum is a planning estimate with unmatched endpoints. No reliable minimum, p95 or Visor comparison follows.

## Digital and boot boundary

The boot path retains persistent files while the radio modification is volatile. A reboot with automatic start armed can reapply it. [persist.sh](../../build/autostart/persist.sh#L23) checks product/build, changes runtime security state before the off/charger checks and can continue to radio startup after stock UI fallback. Close hides the view. Restoring scan words cannot establish a stock radio session. A command guard is limited evidence about its own path. System-wide RF silence was not measured. Treat digital coexistence and clean return as unverified. No experiment here requires transmitting, changing protected partitions or stopping the display service.
