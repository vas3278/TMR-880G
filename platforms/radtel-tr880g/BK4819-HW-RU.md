# BK4819 A/B — статическая идентификация, stock RT880G G V1.12
Источник HEX blob c0b43a3599bfde271420ee005abbb55812588759, SDK AT32F423. Не аппаратная приемка.
| Сигнал | A | B |
|---|---|---|
| SCN | PA8 | PC7 |
| SCL | PF6 | PC8 |
| SDA | PC9 | PC6 |
| read wrapper | 0801DADC | 0801DB54 |
| write wrapper | 0801DB1C | 0801DB90 |
| send byte | 0801CD9C | 0801CCA0 |
| receive word | 0801CCF0 | 0801CBF4 |
| SDA direction | 0801CD48 | 0801CC50 |

A: PF CLR 0x40, PA CLR 0x100 (0801DB20..2E), write byte three times (0801DB30,36,3C); PA SCR 0x100 at end. Send loop 0801CD9C uses PF6 clock, PC SCR/CLR mask 0x200; receive 0801CCF0 samples PC9, switches direction. B: PC CLR masks 0x100 and 0x80 (0801DB9C..A8), send 0801CCA0 drives PC6, toggles PC8, PC SCR 0x80 end. SDA input/output PC6 via 0801CC50. Read wrappers OR command with 0x80, delay, receive 16 bits. Both byte loops shift MSB first. Timing helper 08024098 and related calls need calibration; do not assume microseconds.

Fingerprint A sequence at 080039B4..080039F8: reg13=03BE,12=037B,11=027B,10=007A,14=0019,49=2A38,7B=8420. B duplicated family at 08003A20 onward; B writes called with 47,74,44,45,75,54,55 and corresponding A sequence. Full seven-value fingerprint directly decoded for A; B identity inferred from matching register and transaction structure. Reference project driver/bk4819.c gain table. 171 and 67 candidate BL references to write wrappers in halfword scan (not exact call counts). Role A/B not proven; do not assign RX/TX until call graph and board validation. PA0/PA1/PA2/PF1 bus remains unidentified, not BK4819.

Next: trace RF startup, read register usage and PA/audio control; passively capture both SCN/SCL/SDA on matching revision. No active GPIO or flashable image.
