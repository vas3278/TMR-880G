# Platform boundary

Shared production algorithms are enumerated in triple/core.mk. Existing TrRxIO,
TrTxIO and TrProbeIO are the RF abstraction interfaces; TrKey and TrDisplayView
are the input and presentation boundary. Do not fork the core per radio.

Each target.mk selects MCU, startup, linker, packer and adapter objects.
The legacy board/driver/app/UI sources remain in their original locations
until their dependencies are isolated. The runtime_hw and probe_hw implementations live in uvk6-v1. Integration is shared. Public headers remain in triple/; no behavior change is intended.

New backends must supply monotonic time, RX tune/sample/audio mute, TX safe
start/stop and permission checks, keyboard/PTT, display, battery, storage and
telemetry. Preserve calibration and enforce hardware-specific TX limits.
No dummy backend may produce a flashable image.
