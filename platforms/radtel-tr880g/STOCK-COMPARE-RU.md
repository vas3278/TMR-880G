# Stock comparison and third bus — EXP090
Sources: https://github.com/rampa069/RT880-flasher/tree/main/HEX
Non-G V1.12A blob 6ee519b438947f78885b7ae41f903ada6b951368; G V1.12 blob c0b43a3599bfde271420ee005abbb55812588759.
Both Intel HEX payloads 175384 bytes, same addresses 08002800..0802D517, zero checksum errors. Full address-wise comparison differs only at 0802AF3A and 0802D479 (41 vs 20, ASCII A vs space). GPS/APRS menus present in both; model-specific code subtraction does not identify GPS. Do not infer hardware presence from shared code.
## Third bus: candidate C-BUS modem, not confirmed
PA0 command, PA1 clock, PA2 reply (candidate), PF1 active-low select. Stock code 08005A80..08005B44 sends command 01 without payload; E0 with two bytes, E1/E2 two bytes. 08005C5C polls E6 with 16-bit status, 08005C8C sends E3 plus byte. 08005B8C/08005BCC read word/byte. These match the CMX867 family C-BUS general reset/control/TX mode/RX mode/TX data/status layout much better than Si4732 command protocol. Exact part and actual population unverified; compatible clones possible. Reference https://www.yic-electronics.com/pdf/CML-Microcircuits%2FCMX867AE2.html and https://dtsheet.com/doc/451524/cmlmicro-cmx867d2 . Manufacturer acknowledges APRS decoding IC at https://www.radtels.com/pages/q-a .
Do not equate APRS AFSK 1200 with AIS GMSK 9600; no AIS capability proven. Identify markings and analog routing before use. Si4732 separate bus remains unresolved.
## UART
GPS menu baud strings 4800..256000; identical in both. USART6 and USART2 literals in routines 080149A0/080149DC, but function roles unverified. PA3 AF7, PA11/PA12 AF8 from GPIO map; no GPS assignment until mux table and receive parser traced. No GPRMC/GNRMC/GPGGA/GNGGA ASCII strings found in simple printable-string scan; parser may compare bytes or use binary format.
No hardware changes, no active GPIO.
