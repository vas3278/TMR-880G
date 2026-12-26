> Текущий стенд — только PA5; CMX/GPIO исключены из рабочего режима.
> Диагностика HDLC и процедура записи событий: [AIS-COMPARE-BENCH-RU.md](AIS-COMPARE-BENCH-RU.md).
> Описания CMX ниже относятся к архивным экспериментам.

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


## 2026-12-18: адаптивная синхронизация PA5 + параллельный CMX tone detector

В первичный A-only AIS bench добавлен новый поток обработки, не заменяя пятифазный декодер:
- `ais_demod`: 100 отсчётов (5 периодов 2400 Гц), скользящие квадратуры Q6, нормированная корреляция с удалением постоянной составляющей. Поиск пяти фаз и четырёх циклических сдвигов NRZI. История 128 отсчётов, оценка DC/amplitude, переигрывание захваченной преамбулы, дробная символьная фаза Q8, период Q16, переходно-управляемая подстройка и ограниченные decision-directed corrections. CRC/HDLC и исходный декодер сохранены, первый валидный кадр публикуется один раз.
- `diagnostics/bsp_cmx868`: RX-only C-BUS, 27 слов программируемого детектора E8, два 4-order Butterworth bandpass 1800–3000/2100–2700 Hz при 9600 Hz, Q13, E2=1E04 (0 dB). E6.b6/b7 — отдельные признаки, опрос целевой 200 us, фронт только после наблюдения clear, тайм-аут b13 и освобождение пинов. CMX868 original b14/b13 reserved; TX disabled by reset/E1=0, никаких TX data. E0 clock 11.0592 MHz как в related stock (не измерено).
- **Кнопка 6 только в AIS bench** — переключить CMX эксперимент после проверки маркировки/разводки; при старте по умолчанию M:OFF. PF1/PA0/PA1/PA2, PB4 low/input (C-BUS backend), PB4 только вход (для точного reset-профиля JTAG допускается временное переключение CFGR во вход; без изменения подтяжки/уровня), без записи PB7, никакой новой RF/TX коммутации. M:INIT → M:ON или M:ERR, при ошибке PA5 продолжает принимать; при выходе в ТМР питание RX CMX выключается и GPIO восстановлены. M:ON означает, что прошёл протокол программирования, а не аппаратную квалификацию сигнала. Значение us — максимальный наблюдавшийся интервал опроса, ограничен отображением 99999. P/M — накопленные кандидаты преамбулы PA5 / принятые временные подсказки CMX, S/G — квыборки / разрывы; UP/DN по-прежнему листают цели.
- `bsp_panel_ais_position`: перенос фронта E6 на индекс DMA-производителя с проверкой CNDTR/half/full flags, без смешивания эпох. Разрыв DMA, некорректный отсчёт или сброс по тайм-ауту активного кадра перезапускают capture/decoder origin; retune/profile/PTT-mode exit сбрасывают подсказку. Признак CMX снижает порог нормированной квадратичной корреляции 600→420‰ только рядом с временной меткой; не порождает пакет без ADC и CRC, не запрещает автономный приём.
- 48 синтетических независимых report с фазой, инверсией, DC, шумом, ±3000 ppm — adaptive-only PASS. Отдельно проверены assisted acquisition, повторные кадры без дублирования, ложная подсказка/шум/CW, тайм-ауты и восстановление GPIO на mock bus, DMA cursor/gap/epoch, старый ADC12 replay, RF и экранные regressions. UBSan host DSP PASS.
- Парный синтетический тест `python3 ais_adaptive_test.py /tmp/ais_replay --benchmark` (80 пакетов на уровень, известны payload и входное модельное sigma): noise 250 baseline/adaptive/both/both+hint = 67/80/80/80; 400 = 46/71/74/74; 550 = 22/34/42/42; 700 = 0/4/4/4. Это не RF PER, не dB sensitivity и не измеренный выигрыш CMX. В этой группе синтетический hint не увеличил итоговое число CRC, но отдельный тест подтверждает assisted acquisition по более низкому порогу.
- На этом этапе CMX не переключается в FSK и E6.b0 не используется для payload (требуется отдельная физическая проверка). Никакого soft MLSE/fusion payload пока нет; синхронизатор — улучшенный hard slicer. Частота 48 ksps номинальна, TMR3 75 MHz/1563=47984.645 Hz; корректор отслеживает отклонение. Целевой интервал E6 polling не гарантируется под TFT/CPU нагрузкой, смотреть us/gaps; реальная амплитуда/полоса/разводка PA5/CMX, аппаратные задержки, CPU/RAM и модемное RF-преимущество требуют измерений. B receiver и совместная работа TMR/AIS ещё не включены, no AIS TX.

### E6.b0 bench: независимое сравнение (2026-12-18)

Реализация следующего экспериментального этапа: [AIS-COMPARE-BENCH-RU.md](AIS-COMPARE-BENCH-RU.md). `ais_modem.c` независим от PA5; C-BUS E2 0x3e00 / 0x5e00 (Bell 202 / V.23, 1200 baud, USART disabled); E6.b0 sampled frequency output, not AIS data. Five timestamped hypotheses at 9600 symbols/s, gaps >104 us discard unfinished frames. Separate CRC result records, no duplicate publication within each decoder; counts across paths intentionally independent. ADC adaptive-only comparison. Host replay tests ideal E6 levels with jitter, bad FCS and gaps, not modem RF validation. No fusion or B routing yet.

### Dynamic PA5 tracking

S original/slow, F independent 11-symbol centered level extrema (fast 1/2, slow 1/8, bounded independent timing), D differential NRZI with adaptive threshold; preamble residual + plateau updates gate adaptation. K9 optional B fallback, default off for comparison. Single CRC delivery, independent close/reset, auxiliary CMX remains unchanged. Paired dynamic and randomized holdout tests in `ais_dynamic_test.py`; exact results and limits in [AIS-COMPARE-BENCH-RU.md](AIS-COMPARE-BENCH-RU.md).

Аппаратное наблюдение RT-880G: ERR2 устранён переводом reset PB4/JTAG во вход,
затем получен ERR3 (PB4 высокий). Stock 1.16 подтверждает иной GPIO backend.
Добавлен отдельный явный GPIO RX probe (K6 после ERR3): PA0 RX_ENABLE,
PA2 read-only, без C-BUS/TMR3/PC3/PF1 изменений; PA5 ADC/DMA сохраняется.
GPIO CRC независим, E — наблюдаемые переходы, us — измеренный максимальный
gap. 9600-baud режим и реальный сигнал пока не подтверждены. Источники,
адреса штатного кода, ограничения и процедура испытания в
[AIS-COMPARE-BENCH-RU.md](AIS-COMPARE-BENCH-RU.md).
