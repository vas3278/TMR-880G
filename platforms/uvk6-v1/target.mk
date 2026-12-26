# Existing DP32G030 backend; platform-owned runtime and probe.
RADIO_MCU := DP32G030
RADIO_CPU := cortex-m0
RADIO_LINKER := firmware.ld
RADIO_PACKER := fw-pack.py
RADIO_ADAPTER_OBJS := platforms/uvk6-v1/runtime_hw.o platforms/uvk6-v1/probe_hw.o
