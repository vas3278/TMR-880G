# AIS/UI — первый программный этап (host, не прошивка)

- ais_decode: поля 1/2/3/18/19, имена 5/24A; поток AIVDM с XOR,
  ограниченной сборкой фрагментов по каналу и timeout. VDO не удаленная цель.
  Один незавершенный пакет на канал. Отдельный вход HDLC с FCS.
  ais_bits: восстановленные NRZI символы, флаги, destuff, CRC через decoder.
  Источник: https://gpsd.gitlab.io/gpsd/AIVDM.html, ITU-R M.1371.
- ais_model: отдельное экспериментальное хранилище 48 записей, имя и
  первый прием аварии, валидность SOG/COG, CPA/TCPA, пересечение, сортировка,
  лидеры, подвал, общий визуальный горизонт и clipping. Порог/горизонт
  передает вызывающий код; сортировка аварий oldest-first — рабочий выбор.
  Пока отдельно от RtNav: перед интеграцией унифицировать хранилище и
  SEARCH, не выделять оба массива в целевой прошивке. Удаление тревог,
  CRC/NOR, политика вытеснения и возраст позиции требуют доработки.
- ui_native: canvas RGB565, первые функции TMR ALL/DETAIL, подвал,
  список, диаграмма. Не полный UI: редактор/меню, CSS R/T, шрифты,
  кириллица, GPS/AIS/battery status, рамки, TX blink, точные маркеры и
  длинные форматы требуют реализации. Не привязан к lcd_queue:
  нужен bounded strip renderer с неизменяемым снимком сцены.
- AIS1 161.975 / AIS2 162.025 MHz, GMSK 9600 bit/s, NRZI, HDLC.
  Следующий этап: доказать наличие сырых discriminator/IQ либо
  восстановленных символов на реальном 880G. Не считать APRS 1200
  трактом AIS; речевой аудиофильтр может подавить необходимую полосу.
  Исследовать регистры/сигнальные пути и стенд с известными записями,
  измерить clock, BER/CRC, CPU/SRAM и влияние на RF scheduler.
- Host и ARM compile-only в CI, не включать новые модули в DIAG image.
  Синтетические тесты не заменяют независимые реальные кадры.
  Не обещать прием по воздуху, TX или сертификацию.

## RF architecture stage
See [RF-AIS-ARCH-RU.md](RF-AIS-ARCH-RU.md): rf_manager, ais_scheduler,
ais_demod (48ksps discriminator prototype). Host/ARM compile-only.

2026-12-17: merged main PCB evidence and shared VHF availability into develop. RF policy requires dynamic aux_path_available; default false. Added pure single-slot integer DP (one switch loses full slot), 563-byte packed decision table, exact exhaustive comparison, stale/epoch/channel/busy/ready gates. Forecast provider must use causal snapshot; no slot map, reservation decoder, multilslot DP or hardware executor yet. Added first-order DC estimator to discriminator (32-sample time constant, fixed point), no timing recovery yet. New modules remain host/ARM compile-only; hardware and triple core unchanged.

Added ais_sim.py: reproducible causal host baseline, whole-slot switch, indivisible blocks in optimizer, persistent normalized reservations from observed valid packets, independent packet PHY outcomes, fixed A/B, block scan, AUTO and oracle/reference comparison. CI quick profile 3 seeds, 4 frames incl. warm-up, 4 traffic pairs; --full runs 20 seeds, 31 frames and 8 traffic pairs. Synthetic generator currently single-slot recurring+random traffic, no real ITDMA wire decoder, collisions, age/alert metrics, synchronization fault or full event-driven replan. 225-slot replanning cadence is a host experiment only. Do not mark T01–T24 complete or integrate as firmware. CSV outputs host data.

Quick experiment found a forced-exploration livelock at symmetric 50% load: tuning alone was not a guaranteed observation. Reserve 8 observed slots on target channel and discard stale plan at end; force a new block after 2 frames without observation. Regression requires progress and observations of both channels. First DC IIR version passed both ±125% offset cases but regressed 3000 ppm; slower tracking under test, 3000 ppm promoted to mandatory synthetic regression. Not PHY qualification.

## Следующий этап: адаптивный PHY
См. [AIS-ADAPTIVE-DECODER-TZ-RU.md](AIS-ADAPTIVE-DECODER-TZ-RU.md): аудит 88b4fbc, PA5 ADC capture + CMX868(A) programmable tone acquisition и эксперимент с E6.b0, корреляция/soft MLSE, парные тесты, аппаратные ворота. План, не реализация. Текущий A-only bench остаётся исходной проверяемой базой.
