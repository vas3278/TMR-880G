# RT880G AIS — аппаратная трассировка и лабораторный этап

Дата 2026-12-17. Offline исследование. Наша станция не подключена.
Предыдущий CI 50003071500: все шаги success, включая RF policy/scheduler
и синтетический discriminator test. Это не приемка радио.

## Второй BK4819: конкретное препятствие

Источник: связанный проект UV98 Plus/RT880, зафиксированный commit
09fd8b120e7589176861f436ef209e46d4e7a29e:
https://github.com/YaziAranea/RT880-UV98-Rust-Firmware/blob/09fd8b120e7589176861f436ef209e46d4e7a29e/research/dual-rx/DRX-00-EVIDENCE-RU.txt
Авторы повторно изучили RT880 V2.pdf стр.1–3 (SHA256
b7858c30fbe6eb8bf57967d57d9985b29951ccffa766ca5ac9240796c9fab32a).
Сам PDF здесь недоступен; ниже выводы их трассировки, не наш осмотр схемы.

- A/U201 основной RX/TX; AF OUT4819 через U501/PC4 в AUDIO.
- B/U400 pin15 LNAIN через L400 47nH и C461 100pF заканчивается
  открытой цепью. Связь с антенной не показана.
- B pin8 EARO -> C433 (NC) -> AF OUT4819B, связь не установлена.
- MOD4819B — вход модуляции вторичного TX (MICN), не его выход RX.
- B33 bit4 связан с TX питанием U403; не независимая антенная ветвь.
- PF0/K200 общий антенный селектор. U501 выбирает один источник.
- В связанном stock 1.16 имеются B init/RX helpers, но не найден
  потребитель B RSSI/SQL в штатной RX работе. Код не доказывает RF путь.
- Согласуется с наблюдением nicFW:
  https://www.patreon.com/nicsure/posts/rt-880-is-very-133417003

Вердикт: для схемы V2 второй RX не подключен; для нашей G ревизии
не подтвержден, не объявлять невозможным или работающим.
Назначение B только RX в нашем проекте сохраняется как архитектурная
цель. Не активировать второй PA. Нужна прозвонка на обесточенной плате
L400/C461 и C433, сверка маркировки и ревизии. Схема конкретного
экземпляра нужна до проектирования аппаратного изменения.

## PA5 и модем

https://github.com/YaziAranea/RT880-UV98-Rust-Firmware/blob/09fd8b120e7589176861f436ef209e46d4e7a29e/research/audio-dsp/DSP-01-EVIDENCE-RU.txt
По related V2: AUDIO--C583 100nF--R565 47k--PA5/TONE (ADC1_IN5/DAC2).
Это AC tap ПОСЛЕ селектора основного звука, не независимый B discriminator.
Нужны DC bias, входное сопротивление, sample/hold settling, полоса.
ADC1 общий с PC2 side/PTT и PA7 battery; PA5 одновременно DAC тонов.
Не включать PA5 ADC/DAC наугад, не захватывать ADC1 вторым владельцем.
В related проекте есть R54-PA5 manual, но результат захвата для нашей
платы не получен:
https://github.com/YaziAranea/RT880-UV98-Rust-Firmware/blob/09fd8b120e7589176861f436ef209e46d4e7a29e/research/r54/PA5-TEST-RU.txt
8kHz голосовой тест не достаточен для AIS.

https://github.com/YaziAranea/RT880-UV98-Rust-Firmware/blob/09fd8b120e7589176861f436ef209e46d4e7a29e/research/radio018/GPS-SI4732-APRS-ANC-EVIDENCE-RU.txt
V2 netnames 868CS/868SDA/868SCK/868REPLY соответствуют PF1/PA0/PA1/PA2.
Stock команды 01/E0/E1/E2/E3/E6 соответствуют CMX868/868A, PB4 выбирает
C-BUS либо отдельный GPIO/TMR3 backend. Модель микросхемы и ревизия
нашей платы все еще не установлены. CMX868A документирован Bell202
1200 FSK, V.22bis 2400 QAM; это не AIS GMSK 9600:
https://www.mouser.com/datasheet/2/976/CMX868A_ds-1627068.pdf
Ни один из документированных модемных режимов не заменяет AIS frontend.

## Выбор пути и стенд
1. Подтвердить B RF input и EARO по реальной плате. Если соответствует V2,
   рассмотреть отдельный приемный модуль или аппаратное подключение B
   с рассчитанной коммутацией/развязкой; пока не выбирать номиналы/пайку.
2. Проверить доступность широкополосного B AF/discriminator отдельно от A.
   Прямой параллельный RX требует независимого отвода; PA5 общей AUDIO
   не считать таким отводом.
3. До этого внешний AIVDM является полноценным логическим источником
   навигации, но не подтверждает прием встроенной антенной.
4. После подтверждения уровней и аппаратного допуска: измерить DC,
   шум, клиппинг, частотную характеристику и sample clock, затем принять
   известный тестовый AIS пакет по экранированному RF тракту.
   Раздельно A/B, затем совместный RX; TX только после отдельной приемки,
   на согласованной нагрузке, не в эфир.
5. Проверить ADC1 арбитраж: capture DMA, пауза/интерливинг PC2/PA7,
   достоверность PTT и battery. Не нарушать SPI3 DMA1 CH3 и RF scheduler.
   Конкретные DMA channel/request и GPIO пока не назначать.
6. Сохранять исходные записи, фактическую частоту выборок, RF channel,
   source, level, deviation, timestamps, overrun, ADC bits, board rev.
   Для replay перевести в centered signed PCM16LE ровно 48000 samples/s;
   не выдавать ресэмплинг из 8kHz за восстановление полосы AIS.

## Offline replay
ais_replay.c: host CLI, исходные PCM16LE 48k, вывод принятых MMSI/типов,
статистика min/max/DC/RMS/clipping и rejected timing hypotheses
(это не число потерянных эфирных пакетов).
ais_replay_test.py: генерирует независимо упакованный type1, CRC/NRZI/
Gaussian-shaped frequency pulses BT=.4; это модель discriminator,
не реальный RF/IQ и не conformance test. Проверяет clean, phase, noise,
наблюдает DC, clock mismatch, high noise. Не маскирует misses.
Систематическое DC смещение за пределами амплитуды ломает sign slicer;
следующий DSP этап — DC estimator, timing recovery и реальные captures.
Запуск:
  cc -std=c11 -O2 -Wall -Wextra -Werror ais_replay.c ais_demod.c ais_bits.c ais_decode.c -lm -o /tmp/ais_replay
  python3 ais_replay_test.py /tmp/ais_replay
  /tmp/ais_replay capture.s16le
Не включено в целевой образ, никаких hardware writes.
