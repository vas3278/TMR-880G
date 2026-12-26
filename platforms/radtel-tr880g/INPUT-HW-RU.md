# GPIO input scanning — EXP090
Stock G V1.12 blob c0b43a3599bfde271420ee005abbb55812588759.
## Candidate keyboard input scan
0801EF1C..0801EFDA: four calls to GPIO input helper 0802439A. PC10 mask 0400 at 0801EF28, PC11 mask 0800 at 0801EF58, PC12 mask 1000 at 0801EF88, PD2 mask 0004 at 0801EFB8. Literal ports 0801EFDC=40020800, 0801EFE4=40020C00; RAM word 20000E30. For each group sets/clears bit 1<<(4*argument+group) according to active-low read. This is consistent with 4x4 key matrix sampling, but row output pins and mapping of key positions not yet established. All four inputs have pull-up in previous GPIO-init evidence.
## PA10 candidate discrete input
080210D0..08021118 reads GPIOA mask 0400, branches on active-low and updates RAM flags. Same input is tested at 0800F8D0, 0800FD70, 080233CE (NMEA handler), among others. PA10 is pull-up. Could be PTT or shared control; role is not proven. Do not assign as PTT driver.
## Other observations
08002F30 configures PA2 input pull-up/down and clears PA0/PA1/PF1 on one path, consistent with earlier C-BUS candidate. PF0 toggling at 08005060 is conditioned on state values 3/4; function unknown.
## TFT correction
UI portrait 240x320, stock controller window 320x240, MADCTL A8 has MV=1. Existing portrait geometry test retained. No runtime driver yet.
## Next
Find callers of 0801EF1C and row GPIO writes; map scan code to key action dispatch. Identify PTT by transition handler and TX arbitration. Trace power-off and audio mute separately. No GPIO writes on board permitted.

## Update
Outputs recovered: PB10, PB2, PB1, PB0 in scan-index order; see PROTOTYPES-RU.md. Decoder found at 080126A4. Physical key names unverified.
