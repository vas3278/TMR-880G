# 1.086 V3 RX-TX candidate
Raw application BIN at 0x08002800, PY32F071. Flash with UV Studio, not V1 packer.
TX enabled with reference frequency checks, battery protection, PTT debounce and TOT. PTT / SIDE1 / SIDE2 address VRS A/B/C. Output uses factory calibration points; actual watts and river power steps require bench measurements. Use a dummy load for first TX.
Physical writes restricted to four 4 KiB sectors B000/C000/D000/E000; a sector must be completely erased or have the exact Triple V3 ownership tag. Other nonempty sectors are not modified. Records have CRC and commit header programmed last. Unknown or partially destroyed ownership tag fails closed; previous active bank is not erased. Settings and user lists have independent atomic banks, not a single combined atomic transaction. Reference logical writes (including migration) remain no-op. Back up full original Flash and calibration before first use. Neither calibration sector nor stock channels are writable by Triple storage.
This is a full-function candidate, not hardware-certified firmware. Confirm RX/TX, W83, saves, reboot persistence, actual output power, stack and power-loss behavior on bench.

1.086: native six-bit microphone gain restored. MIC GAIN 0..8, default 4 (register code 32). Compare RF power and FM deviation against reference before acceptance; PA calibration remains unchanged.
