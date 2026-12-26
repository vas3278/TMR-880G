# Source import

Single source tree from UVK6_0126_release/sources.zip. Existing hardware drivers and triple modules are shared. CMSIS retains Core headers and ARMCM0 device headers with license; unrelated devices, examples and documentation removed. printf retained once. Original upstream README and license retained.

## Current target

The sole firmware target is Triple v0.3.0 RX-TX. The former receive-only firmware target is retired. See [current build policy](docs/CURRENT_BUILD.md). Historical documentation is not a build instruction. Stack high-water mark and hardware behavior remain unverified.
