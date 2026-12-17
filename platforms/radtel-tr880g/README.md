# RADTEL RT-880G (historical target ID radtel-tr880g)
Community reverse engineering identifies AT32F423RCT7-7, Cortex-M4F,
256 KiB flash and 48 KiB SRAM. Confirm on the actual G board before linking
an application. The port build uses Cortex-M4 soft-float ABI until clock/FPU
startup is implemented. Both BK4819 paths require independent verification.

## Build
Run `python3 platforms/radtel-tr880g/build.py` with the same pinned ARM GCC
14.2 toolchain as UV-K6. CI compiles and relocatably links the production
sources from triple/core.mk; reports ELF attributes, size and unresolved
symbols. This is a port object, not executable firmware. The root Makefile
guard stays enabled to prevent use of the DP32G030 linker and packer.

## Hardware integration gate
- Confirm MCU marking, bootloader application origin, vector table and image
  packaging using an original RT-880G firmware and flasher.
- Map power latch, GPIO, clocks, LCD, keys/PTT and both BK4819 buses.
- Map RF routing, PA enable, audio routing, ADC and calibration.
- Map external NOR and protect existing channel/calibration sectors.
- Implement TrPlatformIO callbacks, startup and linker script.
- Validate on hardware; only then emit firmware BIN and switch CI to full build.

## References
- https://github.com/rampa069/RT880-misc (CPU.md, Protocol.md; community findings)
- https://github.com/rampa069/RT880-flasher
- https://github.com/ArteryTek/AT32F423_Firmware_Library
- https://github.com/OEFW-community/RT-890-custom-firmware (related model only)

## 1.087 link-only milestone
Original RT880G-V1_12.HEX starts at 0x08002800; initial vector words are 0x20009298 and 0x08002AC1. Source: https://github.com/rampa069/RT880-flasher/blob/main/HEX/RT880G-V1_12.HEX . The flasher maps addresses relative to 0x08002800. The 246 KiB update span is not a proven safe application allocation. Link-check assumes this span and 48 KiB SRAM with 4 KiB reserved stack; reset traps deliberately and no hardware is initialized. No BIN or HEX is produced. Do not flash. Next: verify G board, reserved flash, vendor startup, power latch and RF-safe GPIO. Existing Makefile flash guard remains.

## 1.088 navigation milestone
Decoded GPS/AIS input API only: 48 target records, automatic 970/972/974 emergency target capture, manual AIS selection, local MOB point, distance/bearing, relative COG arrow only at >=1 knot, closing speed, sorted fresh targets. No AIS demodulator or GPS UART driver yet. SURVIVAL receive-only policy requests GPS without valid fix and blanks display after 15 s inactivity; RF transmission remains prohibited in this module. Timings, target capacity and thresholds are initial engineering defaults, not certified parameters. Next: native TFT layout with fixed PTT-aligned VRS, decoded input adapters, dual RF arbitration, HF receive plans, persistence and hardware tests. AM TX, DSC/AIS TX and HF TX remain research-only, not enabled.

## User interface specification
- [TMR V3 alignment](UI-TMR-V3-RU.md)
- [AIS permanent two-target panel, list and monitor](UI-AIS-RU.md)
- `python3 platforms/radtel-tr880g/ui-layout.py` — host geometry audit only.

## Functional TMR bench (development)
`build_tmr.py` links the unmodified Triple core into a separate executable bench image, using proven startup, 150 MHz (HICK fallback), SPI3/DMA, keypad, side ADC and GPS. Native ALL/DETAIL and compatibility core menu pages, fixed dirty zones. Initial channels M16/R22/VFO145.620. Primary A RX experimental, 64–600 MHz exclusive lower edge, related 1.16 RX route/register evidence; no factory correction or RSSI calibration, no CSS hardware adapter yet, no calibrated audio level. No B RX/TX, PA/TX denied, no NOR writes; channel/settings edits RAM-only. Shared scheduler synchronous bounded RF bus calls need real latency measurement, not guaranteed 1 ms. Not a release or hardware-qualified firmware. See `tmr_radio.c`, `tmr_target.c`, `tmr_ui.c`.

## Production/diagnostic separation
DIAG01/02 are retained as laboratory images and host regressions; no separate diagnostic application is embedded in the functional TMR bench. It retains verified BSP/startup, bounded startup-only UART markers, and GPS receive/parser (no GPS raw JSON logging). Runtime UART uses the existing common V3 menu (OFF/WINDOWS, UART baud 9600..460800, default OFF/115200) and unmodified W83 byte stream; bounded 8 bytes per loop, no JSON heartbeat or capture multiplexing. Baud changes wait for hardware TC; rejected divisors are not retried until setting changes or OFF/ON. At HICK8 fallback some rates may be unavailable; no claim of bench validation. Settings remain RAM-only. Native menu rendering and full GPS fix integration are separate work. Startup markers remain at 115200 for recovery; diagnostic menu OFF suppresses runtime stream, not early startup/fault markers.

## Single RX/TX firmware package (bench)
Only TMR-880G-RX-TX-BENCH.bin, manifest and sizes are exported; DIAG binaries are no longer built or packed by either CI workflow. Laboratory sources and host tests remain for regression. FM TX uses BK4819A only, common V3 PTT ownership and TOT, calibrated low/mid/high PA codes, TX half of split channels, CTCSS/DCS. Factory tuning is read-only, two identical reads per chunk from primary/backup stock calibration; JEDEC EF4016 and marker 9A required, each TX selection validated, no ROM/synthetic power fallback. Stock 1.16 reference: https://github.com/YaziAranea/RT880-UV98-Rust-Firmware/blob/main/research/radio018/EVIDENCE-RU.txt and research/frequency/EVIDENCE-RU.txt; related-board evidence, not measurements on our unit. Initial bench limits 136–174, 400–480 MHz and river 300.025–300.500 / 336.025–336.500 MHz; AM/HF/secondary/AIS/DSC TX unavailable. TX setup is cooperative at the 10ms settling boundary, PA enabled last, readback and independent shutdown on failure; unknown side ADC inhibits PTT. Test only on suitable dummy load with power/current/frequency/deviation monitoring; no physical TX acceptance or watt calibration yet. NOR writes/settings persistence, RX CSS hardware, roger and battery ADC/low voltage inhibit remain pending. Startup markers retained, runtime W83 unchanged.

TX follow-up: a denied calibration/profile must not invalidate an idle RX; release after the link-ready step cancels before PA code. A second foreground visit and fresh raw PTT are required before PA, stale ADC >5ms inhibits. PF0 must remain LOW. NOR read opcode/address, range rejection and TX GPIO interlocks have host regressions. Real release latency remains to be measured.

Keyboard regression: older functional RX-only adapter passed constant inhibit=true to tr_runtime_tick_tx; TX_FAULT suppressed controls and RX indefinitely. Invalid ADC/PTT also suppressed controls via raw=0xff. The independent RT880 PTT admission gate now presents release to core on invalid/disabled TX, aborts RF and disarms until valid all-release for 20 ms. ADC/PTT initialization failure no longer prevents UI/RX startup; both still block TX. Integrated host regression reproduces old failure and executes real V3 arrow, power and TM/WINDOWS menu actions with unavailable TX/invalid ADC, as well as boot-held, ADC fault, rearm and release.

TX availability follow-up: PB6 and PC2 have independent release qualification; missing/invalid/stale side ADC no longer disables the main PTT. No global calibration/PTT inhibit passed to core; admission and actual calibrated RF start are separate. Actual missing PA data still rejects TX start; no guessed PA power. JEDEC manufacturer/capacity no longer hardcoded to EF4016, read-only valid tuning copy fallback is attempted on primary read/marker failure. Filter indices outside explicit stock tables use the documented stock default coefficients. RX/TX frequency, AM and RF fault protections unchanged.

River bench: primary FM TX accepts continuous 300.000–300.500 and 336.000–336.500 MHz in VFO and all existing river channel TX halves, at LOW/MID/HIGH, for dummy-load characterization. Stock calibration selection is zero-based band 5 / point 12 and band 6 / point 3 respectively; these are distinct factory PA entries, not measured watts. New host regression uses actual core channel selection and direct tuning with distinct synthetic table values, including duplex TX frequency, all power levels and band edges. No factory calibration writes or power override introduced.

Rapid PTT re-key: no one-second software lockout in the TX FSM. A synchronous RF call can leave a pending side ADC conversion stale; fresh bounded ADC recovery discards that old result, starts a new conversion, and restarts the pipeline immediately. PTT is sampled again after RF work, before PA; if release is seen there it is delivered to the common runtime immediately. W83 existing type-4 events 40/41 (qualified PTT down/up per slot) and 42/43 (actual PA active/off) distinguish RF timing from display latency. No framing/harvester change. A small TX/RX header zone is prioritized after initial background, independent of large VRS redraws. Host tests exercise rapid rekey 5–200 ms, fresh ADC recovery and priority queue. Physical latency still requires measurement.

2026-12-17 bench feedback: A LOW/MID/HIGH 2.8/10.0/10.8 W, B 3.2/3.5/6.7 W, C 3.9/5.8/10.3 W into dummy load; Operator subsequently confirmed the default frequency mapping: A=M16 simplex 156.800 MHz, B=R22 simplex 336.050 MHz, C=VFO simplex 145.620 MHz. These are measured RF output powers; battery voltage, meter uncertainty and PA codes were not recorded. No 300 MHz measurement yet. About 30% keypad misses; keyboard backlight remains on after LCD timeout. Production cooperative scan now verifies only the candidate column after a complete forward pass, preserving 1 ms settle and idle-row rejection; no duplicate V3 20 ms debounce, invalid scans never synthesize release; prolonged error cancels held input. PA9 keyboard light follows PA4 LCD timer. W83 type-4 events 44/45 key down/up (slot field = TrKey enum), 46 rejected scan (rate limited), 50..52 selected power level and 64..127 actual programmed six-bit PA code (slot=VRS) on confirmed TX. No change to power selection or NOR data until measured transfer curve. No protocol framing change.

Native 240x320 UI: selected VRS has static cyan 3–4 px frame and distinct blue fill on ALL and DETAIL. RX/TX indications remain separate; detail tiles use larger labels. Replaced legacy 128x64 menu scaling and marching ants with full-height native two-column rows, English/Russian labels, cyan selection and yellow edit outline, actual menu values, channel editor/list/delete, engineering warning and direct input. Shared controls and menu IDs unchanged. Host native callback test uses 4-row DMA stripes and verifies zone bounds, selection colors and coverage across menu/editor states. RF and power unchanged.

2026-12-17 batch: confirmed bench powers M16 156.800 MHz 2.8/10/10.8 W, R22 336.050 MHz 3.2/3.5/6.7 W, VFO 145.620 MHz 3.9/5.8/10.3 W, R5 0.9/1.6/2.2 W. PTT rapid rekey physically confirmed by operator. MID per-point quarter interval initial bench setting for VHF points 2/4 and river336 point3; LOW/HIGH and all 300 MHz codes unchanged, no NOR write or watt claim. UI: station-control independent of view, yellow static frame, 4px margins, fixed text position, brighter blue, bright RX, actual softkey legends. Shared backlight unchanged.
Key 1 toggles exclusive first receiver AIS RX-only/TMR (not during TX/menu/control). AIS owns ADC1 and primary A, no TMR scheduler or PTT in AIS; exit restores voice filter state, PC2 ADC and release-to-arm. Prototype PA5 analog capture 48ksps nominal via TMR3 TRGO/DMA1 CH1, 512 circular samples (LCD CH3 unaffected), only 150MHz profile; BK4819 RX filter bypass/discriminator per V3 register list. PA5 analog path and actual PHY not qualified; no claim of valid reception. AIS executor uses existing tune/settle/listen state machine; default fixed AIS1 while UNSYNC per TZ; 2 AIS1, 3 AIS2, 4 manual alternating benchmark, not predictive AUTO. No trustworthy slot phase/reservation input yet; DP remains host-only until qualified. Decoded CRC-valid target list and sample counters on screen. No B/HF/TX in AIS. No simulated targets. See hardware evidence doc.

AIS bench error codes: 1 RF-off/filter snapshot, 2 ADC/timer/DMA acquire, 3 tune, 4 capture start, 5 no ADC blocks for 100 ms, 6 ADC/DMA fault. TX adapter independently inhibited throughout AIS; original overview restored on exit. Host MMIO verifies ADC/DMA setup, overrun and restoration without changing TFT DMA. Synthetic ADC12 replay must populate one real CRC-validated test target; it is not embedded in production.

RT880G softkey legends: physical one long turquoise stroke (left) and two short orange strokes (right), 24×5 px vector/pixel marks with rounded ends and 4px gap; SELECT/OK and BACK/CANCEL below, localized. No text hyphens used as substitutes. Native UI host regression checks each pixel of the key marks in menu and station control. Input semantics unchanged. Build deferred to next agreed batch.
