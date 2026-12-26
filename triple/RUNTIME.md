# Triple runtime — current target

The only supported firmware target is Triple v0.3.0 RX-TX. The experimental receive-only build described by this file in earlier commits is retired. Its original description remains available in Git history.

The runtime integrates the RX scheduler, controls, display, PTT arbitration and TX state machine. See `runtime.c`, `runtime_hw.c`, `scheduler.c`, `tx_fsm.c` and `ptt_input.c` for the actual implementation. Preserve the frequency restrictions, TX fault handling and timeout protection. Receive-only channels remain supported as a channel policy, not a separate firmware image.

Run `make host-test` in a suitable build environment. The GitHub Actions workflow builds the single RX-TX target. Hardware timing, RF behavior, emergency TX shutdown and stack margin must still be verified on a bench.

See [current build policy](../docs/CURRENT_BUILD.md).
