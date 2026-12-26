# RT-880G — аппаратный реестр, EXP089
Дата: 2026-12-04. Уровни: R — внешний референс, B — проверено на нашей плате (пока нет), U — неизвестно. Никакие GPIO не назначать по аналогии.
| Узел | Данные | Уровень |
|---|---|---|
| MCU | AT32F423RCT7-7, 150 MHz max, 256 KiB Flash, 48 KiB RAM, single precision FPU | R |
| Вектор приложения | 0x08002800, SP 0x20009298, reset 0x08002AC1 по G V1.12 HEX | R |
| UART загрузчика | 115200 8N1, блок 1024 | R |
| SPI NOR | 4 MiB по утилите резервирования; JEDEC и карта неизвестны | R |
| TFT | 2.4 inch color; контроллер, разрешение, шина и GPIO неизвестны | R/U |
| RF1 | BK4819 RX/TX | R |
| RF2 | BK4819 TX для ретрансляции; независимый RX не подтвержден | R |
| GPS | G модель; UART, питание, протокол неизвестны | U |
| PTT, keys, PA, mute, latch, ADC | GPIO неизвестны | U |

Критическое изменение: [отчет nicFW 2025-07-05](https://www.patreon.com/nicsure/posts/rt-880-is-very-133417003) описывает второй BK4819 как TX-only и коммутируемый звук первого. До опровержения на конкретной ревизии считать один RX, не обещать параллельный AIS. [nicFW manual](https://github.com/rampa069/nicfw880-manual) указывает ограничения серийных номеров >300; это не универсальная граница совместимости TMRadio.
## Источники
- https://github.com/rampa069/RT880-misc (CPU.md, Protocol.md; данные сообщества).
- https://github.com/rampa069/RT880-flasher (HEX G V1.12, SPI backup, обновление).
- https://github.com/ArteryTek/AT32F423_Firmware_Library (CMSIS startup GCC, linker xC, GPIO, DMA, ADC).
- https://github.com/OEFW-community/RT-890-custom-firmware (AT32F421, только архитектурный аналог).
- https://github.com/nicsure/RT880-FlasherX и https://github.com/nicsure/RT880-WebSerial-Firmware-Flasher (альтернативные инструменты).
## Ворота аппаратной приемки
1. Фото обеих сторон, маркировки MCU/NOR/RF/LCD/GPS, ревизия и серийный диапазон.
2. Сохранить штатный G образ и два независимых совпадающих дампа NOR, SHA256; не стирать калибровки.
3. Дизассемблировать штатный G startup и обращения к GPIO/USART/SPI; сверить пассивными измерениями.
4. Подтвердить power latch, reset, PA-off, RF switch и mute до любых активных операций.
5. Подтвердить карта Flash/защита и процедура восстановления. Не выпускать BIN/HEX до выполнения ворот.
