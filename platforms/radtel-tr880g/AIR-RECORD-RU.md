# Инженерный регистратор эфира PA5 (AIRREC3 на линии, AIRREC2 в файле)

Штатный вход: долго M → SERVICE (СЕРВИС) → ТЕЛЕМ. → AIR REC (ЗАПИСЬ) → M.
START выбирает запись, M запускает. В остальных строках M открывает редактирование,
цифры вводят значение, UP/DOWN изменяют его, M подтверждает, EXIT отменяет.
Для FREQ ввод как в VFO: 433500 = 433.500 MHz, 16197500 = 161.97500 MHz.
START повторно начинает новую серию. EXIT при выгрузке останавливает серию
после текущего пакета; основная PTT прекращает захват, но не включает передачу.
Нормальный экран не имеет команды записи. При записи оба штатных диспетчера
приостановлены, в меню RX OFF. Возврат восстанавливает исходный режим 1/2/3,
ADC боковых PTT и RX-регистры; повторный TX требует свежего отпускания PTT.

## Настройки

* FREQ: 64.00001–600 MHz, шаг аппаратного синтезатора 10 Hz. Ограничение
  действующего первичного RF A; не гарантия чувствительности по всему диапазону.
* BLOCKS (БЛОКИ): 1–1000 (по умолчанию 20). Запись без ШП, триггера, преамбулы.
* ADC RATE: 1–5 отсчётов на 9600 условных символов/с; default 4 (38402 Hz).
  Для произвольного эфира это частота дискретизации, привязка к АИС не нужна.
* AF MODE: DISC (как штатный AIS), FM AF, AM AF. Усиление AF GAIN от −4 до
  +26 dB относительно B0A8, default +18; GAIN1 0/−6/−12/−18 dB,
  DAC GAIN 0–15. FM GAIN отдельные 0/+6 dB после демодуляции.
* ALC ON/OFF (REG4B bit5).

* RF BW / WEAK BW: индекс 0…7 каждого фильтра, отображается паспортная
  полосa по 0.1 dB с учётом BW MODE (6.25/12.5/25 kHz).
* HPF 300, LPF 3K, DEEMPH, COMPAND — раздельные переключатели.
* SETTLE 10–100 ms. Регистратор не читает и не пишет 7E, 54, 55, 75.
  В AIRREC2 на месте этих четырёх слов передаётся FFFF. Для новых серий
  используйте комплектный считыватель, старые записи поддерживаются.
* Настройки записи копируются при входе из профиля AIS и живут до выхода из ЗАПИСИ и записываются в каждом файле;
  формат существующего энергонезависимого журнала TMR не меняется.

Регистр R48 для +18 dB default = B2E8, R43 = 7E28, ALC bypass.
Документ BK4819 V3 Registers List 2020-12-18:
https://alfaexploit.com/files/BK4819V3Registers_List_20201218.pdf

Па5 DMA 128 отсчётов, без программной фильтрации или изменения отсчётов.
Плотная упаковка 12 бит, буфер захвата — объединение рабочей памяти MLSE
и кольца, без динамической аллокации. Длительность автоматически
максимальна для выбранной частоты АЦП с учётом телеметрии четырёх
регистров около 1 раза в ms; значения имеют индивидуальные координаты
по АЦП, пропуски обозначены FFFF. Реальный период — 75 MHz / divider.
Между пакетами неизбежен разрыв на выгрузку по UART (фиксированно 115200 бод) и обслуживание
клавиатуры. Нет непрерывного многопакетного потока сквозь этот разрыв.
ADC timeout/overrun/gap завершает серию с маркированным частичным пакетом.

## ПК

В Windows распакуйте архив целиком, запустите Telemetry.bat и выберите COM-порт и нажмите «Старт». См. TELEMETRY.md и AIRREC3.md. Нужны Python 3 и pyserial. Запустите считыватель до нажатия START на станции.


Выполнить на ПК: `python -m pip install -r requirements-air-record.txt`.
Подключить обычный UART-переходник, например `python air_record_read.py COM3 --out air.bin`
либо `python3 air_record_read.py /dev/ttyUSB0 --out air.bin`.
Открыть программу **до** START. Ожидаемое количество берётся из заголовка,
автоматическое сохранение валидных пакетов в air.bin, настройки/метаданные
каждого пакета в air.jsonl. При остановке серии вручную можно прервать
программу Ctrl+C — полученные пакеты сохраняются. Проверка сохранённого
файла без радиостанции: `python air_record_read.py --input air.bin`.

## Архив AIRREC2, little endian

| Offset | Type | Description |
|---:|---|---|
| 0 | 8 bytes | AIRREC2 + LF |
| 8,12,16,20 | u32 each | sequence, uptime ms, RF Hz, timer Hz |
| 24,26,28,30 | u16 each | divider, rounded sample rate, count, capacity |
| 32,34,36 | u16 each | BK rows, row step in samples, requested packets |
| 38–41 | u8 each | flags, AF mode, nominal SPS, settle ms |
| 42–65 | 12×u16 | read-back registers 2B,31,43,48,4B,FFFF×4,47,30,33 |
| 66–69 | 4×u8 | measured register addresses 67,65,63,64 |
| 70–79 | reserved | zero |
| 80 | count×1.5 bytes | unmodified PA5 ADC12 packed pairs |
| after ADC | rows×16 bytes | 4 pairs of u16 sample index + u16 register value |
| end | u16 | CRC-CCITT (init FFFF, poly 1021), little endian |

Flags: 1 DMA gap; 2 ADC error; 4 timeout; 8 operator stop.
The old AISREC1 reader remains available for historic datasets; do not
feed AIRREC2 to old tools. New firmware never uses the old trigger in live
operation. Physical RF/ADC timing, readback and UART must still be checked
on a real RT-880G before field use.
