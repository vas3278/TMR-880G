HISTORICAL DOCUMENT - not current build instructions. See docs/CURRENT_BUILD.md for the sole supported target.

# UV-K6 Triple Radio — integration checkpoint 0.1.1

Base: supplied F4HWN 4.3 archive. This is a source-only integration scaffold, NOT a receive-only firmware and NOT suitable for flashing. Stock radio behavior, including TX, remains unchanged. No new RF control is wired up.

Changes: Makefile adds triple/triple.o and triple/integration.o; APP_Update calls one-time initialization of the independent state. Host smoke tests pass with cc -std=c11 -Wall -Wextra -Werror triple/triple.c triple/integration.c triple/test.c. Make dry run includes both objects. ARM build blocked by missing arm-none-eabi-gcc.

## Integration points
- driver/keyboard.c: KEY_SIDE1 and KEY_SIDE2 share the matrix polling path; main PTT is GPIOC and handled separately in app/app.c. Need independent side-button sampling and release handling before assigning three PTTs.
- app/app.c: DualwatchAlternate uses boolean inversion of RX_VFO. Replace with scheduler that skips disabled slots, stops on valid RX, resumes after RX; handle all-disabled explicitly.
- settings.h: VfoInfo[2], ScreenChannel[2], FreqChannel[2], MrChannel[2]; radio.h: VfoState[2]. Audit all two-slot assumptions before expanding; do not change EEPROM layout blindly.
- radio.c: RADIO_SetupRegisters(false) is existing retune path; RADIO_PrepareTX and lower-level TX paths need audit before any RX-only image is released.
- ui/main.c: UI_DisplayMain is rendering entry point. Real 128x64 bitmap layout and Cyrillic glyphs required.
- Next: baseline ARM build, inspect flash/RAM map, then wire RX-only scheduler and display. Verify actual hardware revision and preserve calibration EEPROM before flashing.
- Channel plans, per-channel SQL persistence, tuning steps and intelligent squelch are not implemented. Existing core has zero-initialized profiles and must not be used to tune hardware until validated.

## 0.1.2 — offline raster renderer
Added display.c/h and display_test.c. Renderer takes an explicit view, writes 8 LCD pages (page 0 status, pages 1–7 body), does not call hardware. Three 18-pixel rows, two unused bottom pixels. Includes compact Cyrillic labels, channel numbers, direct frequency to 10 Hz, SQL, RX history, RX OFF, RX/TX inversion and selected underline. Host test verifies inversion is confined to active row; preview is generated from actual bytes. No UI hook yet: stock display and TX remain unchanged. Channel number zero is treated as unset pending verified plans. SQL glyphs and Cyrillic are preliminary. Battery is an input, not measured. ARM compiler unavailable; do not flash. Next: baseline ARM build and safe RX-only integration, then connect display to actual state.
Host test: cc -std=c11 -Wall -Wextra -Werror triple/display.c triple/display_test.c -o /tmp/trdisplay && /tmp/trdisplay

## 0.1.3 — offline keyboard controller
Added controls.c/h and controls_test.c; Makefile includes controls.o. Debounced single-key input, 600 ms hold, 120 ms repeat, short action on release, numeric input, cancellation, selection, mode switching, RX toggle/restore, SQL and keyboard lock. Tune, channel selection, power, menus and monitor emit events only; no hardware consumer yet. Direct input accepts 6–8 digits with three MHz digits; range validation still required. No hardware key mapping or simultaneous key support. SQL remains profile-based pending per-channel storage. Host tests pass. Stock TX remains unchanged; do not flash. Next: verified channel plans and tuning event consumer, then hardware integration.
Host test: cc -std=c11 -Wall -Wextra -Werror triple/triple.c triple/controls.c triple/controls_test.c -o /tmp/trcontrols && /tmp/trcontrols

## v0.1.4 — PTT confirmation of partial frequency
Use tr_controls_ptt_down before any hardware TX request. Three to eight digits are right-padded to nine digits (Hz, 10 Hz resolution). Same-slot PTT commits; other-slot PTT cancels editing. Invalid input preserves the old profile and blocks the request. Direct commit remains RX-only (TX permission cleared). Temporary conservative RX validation 50–600 MHz, not a TX authorization. Hardware hook, full channel plans, tuning and ARM build remain pending. Host tests: test, controls_test, ptt_input_test, display_test.

## v0.1.5 — configurable plans and tuning
Added immutable caller-supplied sorted channel tables (max 128 per plan), cyclic selection, separate RX/TX frequencies, per-slot direct step (default 12.5 kHz), shared per-channel SQL cache in RAM, and keyboard event handling. TX authorization remains false on channel load. No production plans installed: plan_test uses three marine examples only; Russian river and full marine tables require authoritative verification. Direct SQL remains profile-based; EEPROM and hardware hooks absent. All five host tests pass. Do not flash: stock TX remains unchanged.

## v0.1.6 — candidate built-in receive-only tables
Installed a conservative subset of two-digit international marine analogue channels and 27 Russian river channels. Not complete or certified. Marine reference: https://www.navcen.uscg.gov/international-vhf-marine-radio-channels-freq ; regional/digital/reassigned channels omitted pending validation. River reference: https://seacomm.ru/dokumentaciya/stati/organizatsiya-radiosoobshcheniya-v-rechnom-sudokhodstve/ and SRS-305 manual https://navmarine.ru/wa-data/public/site/documents/navcom/srs_305_re_2.pdf ; channel 22 is 336.050 MHz, not 330.050. Additional river channels 71–73 omitted pending confirmation. All new profiles disallow TX. Width/power restrictions and national allocation validation remain pending. Six host test executables passed. No hardware integration or ARM build; stock TX remains unchanged. Do not flash.

## v0.1.7 — experimental independent squelch and SIG
Added squelch.c/h, independent per-slot runtime array, normalized synthetic inputs, SQL/AUTO/SYL candidate thresholds, attack and hang, independent SIG expiry (3 s) and RX history (60 min). SYL rejects missing voice input; amplitude alone is not a validated speech detector. Caller must provide contiguous samples from one tuned channel, clear pending state on retune via leave, reset on channel change, disable on RX OFF, and expire all slots periodically. Monitor must bypass this module without recording a synthetic RX event; scheduler/monitor integration is pending. Display accepts independent SIG and strength; SIG can coexist with RX age. Driver exposes RSSI, glitch and voice amplitude but normalization and real speech discrimination are unverified. Seven host test executables pass. No ARM build or hardware integration. Do not flash.

### 0.1.8
Host-only scheduler with injected mute/tune/sample callbacks. Round robin, bounded probe, active hold, monitor and TX-request suspension. Initial settle 25 ms, probe SQL/AUTO/SYL 60/100/180 ms; not calibrated. No hardware hooks. Monitor does not create RX history. Interrupted real RX ends its history interval. Adapter must supply fresh valid samples; active sample-loss watchdog remains to implement. No ARM build.
