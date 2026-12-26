# Integration status
The CI link check injects tr_v3_run after reference board/radio/calibration init.
It is not a release target. TR_V3_BENCH_TX and TR_V3_VERIFIED_FLASH_LAYOUT remain undefined.
Reference SETTINGS_InitEEPROM can write reference settings; do not flash this build.
Remaining: standalone minimal startup, verify RAM/flash map and bootloader packaging, test raw flash under power loss, measure power and RX timings on hardware. LED coded blink and full per-slot TDR4 visit statistics are not yet ported. Reference TX frequency check stays enforced. No verified watt mapping or river-band power increase on V3.

Update: standalone bench packaging workflow now replaces reference foreground startup and suppresses logical flash writes. LED coded blink and per-slot timing counters ported. All changes require CI and hardware confirmation; no production TX or writable storage release yet.
