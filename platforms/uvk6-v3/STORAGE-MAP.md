# Triple Marine V3 physical storage contract

Pinned reference: armel/uv-k1-k5v3-firmware-custom @ 83bb4dc1c441c14070b93833dd036eac1937313e.
Sources: App/driver/eeprom_compat.c, App/driver/py25q16.h, App/driver/mb_flash.h, App/settings.c.
Standalone only; upstream logical writes disabled, multiboot disabled.

Physical erase sectors (4096 B each):
| Sector | Address inclusive | Payload | CRC |
|---|---|---|---|
| Settings A | 0x00B000–0x00BFFF | 64 B | offset 60, 4 B |
| Settings B | 0x00C000–0x00CFFF | 64 B | offset 60, 4 B |
| Users A | 0x00D000–0x00DFFF | 32 B header + 64 x 24 B records | offset 28, 4 B |
| Users B | 0x00E000–0x00EFFF | 32 B header + 64 x 24 B records | offset 28, 4 B |

All fields little-endian. Settings layout: triple/rx_store.h; users layout: triple/user_store.h.
Each sector reserves bytes 4080–4095 for a diagnostic ownership marker. Marker is not an integrity requirement.
All other bytes reserved. No writes outside these sectors. Logical EEPROM 0xB000 maps to physical 0x010000 (calibration); do not use logical API.
Boot: validate both records independently, choose newest valid generation, repair invalid peer; if both invalid initialize defaults and commit both banks. If both valid no write. Magic/generation committed last, readback verified. Never erase active valid copy. No initialization on reported read failure.
The pinned upstream config footprint ends at 0x00A178; 0x00B000–0x00EFFF is explicitly allocated by Triple, not a general claim of compatibility with arbitrary third-party firmware. Back up external flash before migration from other firmware. Hardware read/write failure testing still required.

Standalone configuration no longer reads upstream channels, VFO or settings. The existing Triple sectors at B000–EFFF remain stable to preserve already stored data. The rest of bank 0 is reserved for Triple and need not be erased merely to remove a dependency. Factory calibration remains at 0x010000. No upstream configuration is restored or used by the new startup.
