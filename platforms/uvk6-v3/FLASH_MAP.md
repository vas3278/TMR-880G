# V3 external flash: write gate
PY25Q16 is 2 MiB with 4 KiB erase sectors. Reference EEPROM mapping:
- 0x000000–0x008FFF: channels, names, attributes
- 0x009000–0x00AFFF: VFO and settings
- 0x010000–0x010FFF: protected calibration sector
- 0x011000–0x011FFF: boot logo
- 0x018000–0x01FFFF: RX/TX log
Other regions may be occupied by multiboot firmware/config banks and overlays.
No region is allocated to Triple Marine until the full map is verified.
Do not reuse V1 EEPROM offsets as physical addresses.
Storage writes remain unimplemented; platform readiness must fail.
Before enabling writes, reserve independent erase sectors for redundant banks,
verify power-loss recovery, and preserve a full original flash backup.

## Reference map review
Pinned upstream App/driver/mb_flash.h and App/apps/flashmap/flashmap_app.c reserve 0x020000–0x0BFFFF for firmware slots, 0x0C0000–0x0FFFFF for config banks, 0x100000–0x101FFF for markers, 0x102000–0x1C9FFF for overlays/reserve, 0x1CA000–0x1DDFFF for assets, and 0x1DE000–0x1FFFFF for Sonic interoperability.
Proposed Triple-only allocation within bank 0: B000/C000 settings, D000/E000 users. These sectors are outside the reference EEPROM mappings but inside its config-bank envelope. Not certified free on actual devices. No hardware writes until backup, ownership and physical addressing verified. Host test models interrupted 8-byte logical writes, not physical NOR erase/program or atomic cross-bank settings+users commits.

## EXP083 RX-TX candidate
Physical writes enabled only for four listed sectors, guarded by entire-sector blank check or exact ownership tag at sector end. Foreign nonblank contents are preserved, failure reported. Raw writes verified in <=32-byte pieces, header committed last; no large staging buffer. Logical stock writes remain disabled. Separate settings and users transactions; not a combined atomic commit. Hardware backup and validation still required.
