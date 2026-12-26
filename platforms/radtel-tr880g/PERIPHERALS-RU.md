# GPS, TFT, HF receiver — stock G V1.12, EXP090
Source HEX blob c0b43a3599bfde271420ee005abbb55812588759. Static Thumb evidence, not hardware verification.
## GPS
080233A0..080234C4 RX handler tests USART2 40004400 (literal 080234C4), reads byte, buffers ASCII, checks '$' and '*', checks offsets 3/4/5 for RMC, GGA, TXT; dispatches at 0802343A/08023462. USART2 setup 080236C8. Physical RX/TX pins and power still unresolved; PA3 AF7 is candidate only. USART6 handler 080234E0 has binary framing, not NMEA; 08023704 config. Do not assign external connector without verification.
## TFT
SPI3 40003C00 send byte 08017780, literal 0801779C. DCS command wrapper 0801775C toggles PC13 (mask 0x2000). SPI3 init 0801763C..08017724 mux PB3/PB5 AF6; PA15 AF6 also configured. Command sequence 08017468..080175E8: 11,36 A8,3A 05,B2 0C 0C 00 33 33,B7 35,BB 2B,C0 2C,C2 01,C3 23,C4 20,C6 0F,D0 A4 A1,E0/E1 gamma,29. ST7789 family strong candidate, 16-bit RGB565. Full window 080175EA..08017624: X 0000..013F (320), Y 0000..00EF (240). Controller address window 320x240, MADCTL A8 has MV=1. Physical/UI portrait 240x320; rotation handled in driver, offsets and exact panel unknown. PC14 toggled in preceding init 0801743C..0801745C (mask 0x4000), reset candidate. PA15 AF6 role unresolved. Do not drive pins.
## HF receiver
I2C1 40005400 setup 0801DF98..0801DFDC, PC0/PC1 AF7 from masks and mux calls. I2C send 0801DF70 uses address argument 0x23, command buffer tables around 0802D1A0..0802D235 contain length-prefixed Si47xx-like commands e.g. SET_PROPERTY 12, GET_REV candidate 10, AM_TUNE_FREQ 40, AM_TUNE_STATUS 42, AM_RSQ_STATUS 43, command 48 unresolved. Exact Si4732 variant and address convention need verification. PC0/1 peripheral configuration additional to general GPIO-init.
## SPI2
0801035C..08010428 SPI2 40003800, PB13/14/15 AF5, PB12 output candidate CS (F44F 5080 = 0x1000). NOR assignment not yet confirmed by JEDEC/read commands.
All assignments static only; active GPIO disabled.

Further audit: PA15 AF6 candidate SPI3 NSS; PC14 reset-like HIGH LOW HIGH at 08017436..08017462. No backlight assignment or timing calibration. USART2 and USART6 independent configuration at 080236C8 and 08023704 respectively. No external UART pin assignment confirmed.
