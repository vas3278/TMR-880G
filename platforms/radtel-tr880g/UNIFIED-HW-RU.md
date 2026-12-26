# RT-880G: объединённая аппаратная карта
Источники: штатный G V1.12 (см. HW-MAP-RU.md), Rust fae6f409ce8e24b45174a539117de2bc383a5c5d, C++ 1ad12daf838c6e57f9a829d47be1c066324e9fec.
- https://github.com/YaziAranea/RT880-UV98-Rust-Firmware/tree/fae6f409ce8e24b45174a539117de2bc383a5c5d/crates/board-pins
- https://github.com/YaziAranea/RT880-UV98-Rust-Firmware/tree/fae6f409ce8e24b45174a539117de2bc383a5c5d/crates/gps-at32
- https://github.com/fagci/rt880-fw/tree/1ad12daf838c6e57f9a829d47be1c066324e9fec/src/driver
A: stock static evidence + agreement of both prototypes; B: prototype evidence; C: unresolved hypothesis; H: our physical board (none). Common schematic source means agreement is not independent physical verification. Rust original code MIT; C++ license not established, factual pin data only, no copied implementation.
| Signal | GPIO | Mode / level | Evidence |
|---|---|---|---|
| PTT | PB6 | input pull-up, low | A |
| Matrix outputs | PB10 PB2 PB1 PB0 | scan | A |
| Matrix inputs | PC10 PC11 PC12 PD2 | pull-up | A |
| Side keys | PC2 | ADC1_IN12 | A |
| Battery | PA7 | ADC1_IN7 | A |
| LCD | PA15 PB3 PB5 PC13 PC14 | CS SCK MOSI DC RESET | A |
| LCD backlight | PA4 | high candidate | B |
| Key backlight | PA9 | high | A |
| RX/TX LED | PA13 PA14 | high; SWD conflict | B |
| NOR | PB12 PB13 PB14 PB15 | SPI2 CS SCK MISO MOSI | A |
| GPS | PA3 PB9 | USART2 RX AF7, power high | B |
| Cable | PA11 PA12 | USART6 TX RX AF8 | A |
| BK A | PA8 PF6 PC9 | CS SCK DATA | A |
| BK B | PC7 PC8 PC6 | CS SCK DATA | A |
| HF receiver | PC0 PC1 | I2C1 SCL SDA AF7 | A |
| HF receiver power | PC5 | high candidate | B |
| C-BUS | PA0 PA1 PA2 PF1 | CMD CLK REPLY CS | A wiring, C identity |
| C-BUS selector/gate | PB4 PB7 | unresolved polarity | C/B |
| Ant relay | PF0 | HF high, VU low | A |
| Audio mute | PF8 | polarity unresolved | A |
| HF TX power | PC15 | high | A |
| TX29/50M switch | PB11 | high | A |
| Audio select | PC4 PC3 | routing unresolved | B |
| Analog audio | PA5 | ADC/DAC/tone | B |
| Unknown input | PA10 | pull-up | C |
ADC keys: provisional SIDE2 1300..1999, SIDE1 2000..2849, ALARM 2850..3100. Original C++ ranges overlap at 2000 and 2850; nonoverlapping partition is our decision, not calibrated. Record raw idle/pressed values and learn before production use. ADC battery divider 300k/47k candidate; use raw counts until voltage calibration checked.
No GPS TX in Rust backend, so identity queries may require physical access to module. UART cable is not native USB. Main power latch and full PA-safe startup remain unresolved; PC15/PB11 alone do not guarantee no TX. Never set allow_active_gpio on this basis. See hw-map.json unresolved list.

## Project decision: main power and GNSS TX
POWER HOLD is not required. Main power is treated as externally/manual controlled; circuit topology not physically verified. Do not configure a speculative latch GPIO. GPS TX is optional and unconfirmed; use passive RX and startup messages. Neither is a release blocker. Complete TX inhibit, board verification and recovery remain mandatory.
