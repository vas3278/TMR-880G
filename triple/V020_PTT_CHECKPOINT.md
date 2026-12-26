HISTORICAL DOCUMENT - not current build instructions. See docs/CURRENT_BUILD.md for the sole supported target.

# v0.2.0 STAND — PTT safety integration checkpoint

Source of requirements: [FULL_TZ](../docs/UV-K6_TRIPLE_STAND_v0.2.0_FULL_TZ.md).

This is a **partial development branch, not a flash-ready firmware**.

## Changes

- The first PTT owner A/B/C remains selected while additional PTT inputs are pressed.
- The owner's physical release stops the logical TX request immediately, even if other PTT inputs remain down.
- A fresh request is impossible until all PTT keys are released and a subsequent press occurs.
- 20 ms debounce is retained for newly asserted PTT bits; released bits clear immediately.
- The RX/TX display snapshot shows TX only after the injected RF adapter confirms active TX.
- TX fault processing disarms PTT while preserving the RX-only production entry point.
- The independent TX state machine still requires a real hardware adapter and hardware safety verification.

## Safety / release gate

Current main firmware remains RX-only when `ENABLE_TRIPLE_RX_ONLY=1`. Merely clearing this flag enters the legacy firmware, **not** the TRIPLE STAND runtime. Do not flash or label this development branch as v0.2.0 RX/TX.

The existing `triple/host-test.sh` is intended to compile and run the native tests including newly expanded `ptt_test.c`, `ptt_input_test.c`, and `runtime_tx_test.c`.

Pending: verified three-key hardware input, TX adapter based on calibrated radio routines, strict RF TX enable policy, independent runtime entry point, menu, EEPROM persistence, bidirectional UART, Windows GUI, ARM build and hardware test.

## Build validation

Host tests and ARM build have **not been executed in this environment**, because this connected private repository cannot be cloned into the local build container and ARM GCC is not installed. Changes are prepared for review and must be validated by GitHub Actions or a configured build host.
