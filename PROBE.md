HISTORICAL DOCUMENT - not current build instructions. See docs/CURRENT_BUILD.md for the sole supported target.

# v0.1.9 — RX timing investigation
Driver audit: bk4819.c reads RSSI 0x67 & 0x1ff, glitch 0x63 & 0xff, noise 0x65 & 0x7f, voice 0x64 (raw). SetFrequency writes 0x38/39; stock frequency units are 10 Hz. radio.c also selects RX filter path and configures RX. SysTick is 10 ms (480000 ticks at 48 MHz). No measured settling time is available.

probe.c is an offline, nonblocking capture harness. Its callbacks are NOT connected to hardware; tune_rx must be an exclusively owned, RX-only operation with PA disabled. Clock callback must be monotonic microseconds modulo 2^32. Samples carry actual start-of-read elapsed time after tune returns; no invented samples when calls are late. Capture up to 64 samples. No serial output during capture. No stock radio behavior changed. Do not flash.

Bench protocol: use a shielded/cabled RF source at safe input levels, no transmission. Compare same-band and cross-band hops (156.625/156.800/300.050 MHz), in both directions, with no carrier, unmodulated carrier, FM tone, speech and noise; vary signal level. Capture at 1 ms initially, repeat with 2/5 ms; record tune duration separately and repeat at least 100 hops per condition. Compare readings against stationary reference and quantify settling percentiles, false opens and speech onset latency. Determine whether VOICE updates while speaker is muted. Do not assume register update rate equals polling rate. Keep old scheduler until measurements support replacement.

## v0.1.10 — experimental hardware adapter
`probe_hw.c` binds raw BK4819 readings and a polled 48 MHz SysTick clock.
Not wired into APP_Update or enabled in Makefile: exclusive RX ownership,
physical TX inhibition, speaker mute and stock RX restoration must be implemented first.
Clock requires polling strictly faster than 10 ms including during driver calls;
multiple wraps cannot be recovered. Register reads are sequential, not simultaneous.
`tune_us` records driver call duration separately from post-tune sample timestamps.
Test profiles: 8x3, 3x8, 3x10, 2x15 ms; sample spacing initially 1 ms.
Measure empty channel, unmodulated carrier, speech, tone and noise; compare same
filter path and cross-280 MHz transitions. No measured hardware timing yet.
AUTO/SYL global selection and per-channel level are agreed requirements, not implemented here.
