# TMR-880G — происхождение и синхронизация

Источник: https://github.com/vas3278/UV-K6-triple-marine-radio
Ветка: feature/multiplatform-uvk6-v3
Точка ответвления: 6ab955cecf1ac36709c8307cc3d393f103472899 (2026-12-11).
История и LICENSE сохраняются. Номер прошивки не меняется.

## Первичное отделение

Сначала создать в GitHub **пустой** репозиторий vas3278/TMR-880G
(без README, LICENSE или начального коммита; видимость выбирает владелец).
Не требуется GitHub Fork: сохраняем оригинальную историю обычным push.
В Git Bash/Linux:

```bash
git clone -b fork/rt880g-bootstrap https://github.com/vas3278/UV-K6-triple-marine-radio.git TMR-880G
cd TMR-880G
git remote rename origin upstream
git remote add origin https://github.com/vas3278/TMR-880G.git
git switch -c develop
bash tools/sync-tmr-core.sh init
git branch main
git push -u origin main
git push -u origin develop
git push origin refs/remotes/upstream/tmr-v3:refs/heads/upstream/tmr-v3
```

Назначить main веткой по умолчанию; запретить force push. Выполнить исходный
workflow Triple Marine вручную на develop, включая host и RT-880G jobs.
До проверки не объявлять main аппаратно подтвержденной версией.

## Контракт

- triple/ — целиком импортируемое дерево, включая тесты; локальные правки запрещены.
- platforms/radtel-tr880g/ — собственный BSP, navigation, survival, диагностика.
- Новые AIS/GPS/двухканальные функции — вне triple/, через TrPlatformIO,
  TrRxIO, TrTxIO, TrProbeIO, события и интерфейсы представления.
- Существующие платформы UV-K6, общие драйверы, Makefile, инструменты и CI
  сохраняются в исходном виде до аудита зависимостей. В частности,
  triple/v3_{bridge,nor,power,storage,bench_guard}_test.c используют
  platforms/uvk6-v3/. Не удалять этот снимок, пока тесты не разделены.
- Изменения API ядра и внешних зависимостей проверяются вручную.
  Сохранение файлов 880G не гарантирует сохранения их поведения.
- .tmr-upstream содержит точный SHA последнего импорта; история экспортируемой
  папки сохраняется через git subtree split/merge без squash.
- В исходной V3 улучшения ядра проходят проверку прежде, чем импортируются.
  Если 880G требуется изменение общего алгоритма, сперва предложить его
  исходному проекту. Не менять triple/ непосредственно в форке.
- Не менять версию без согласования. Не создавать flashable BIN/HEX из
  текущих диагностических сборок 880G. Сохранить ограничения передачи.

## Обновление

На чистой локальной develop:
```bash
git switch develop
git pull --ff-only origin develop
bash tools/sync-tmr-core.sh sync
```

Скрипт получает upstream, отклоняет переписанную историю и локальные правки ядра,
создает sync/tmr-<SHA>, импортирует только triple/, проверяет идентичность дерева
и отсутствие изменений за его пределами, фиксирует SHA и запускает host-тесты,
navigation/survival, TFT, cross-build и диагностический build.
Нужны Git с git-subtree, Bash, Python, host C compiler и ARM GCC 14.2 по CI.
При конфликте или ошибке проверки остановиться; ветку не сливать.
Проверить выведенный список изменений вне triple/ (BSP, тесты, сборка, ABI).
Опубликовать sync-ветку, открыть PR в develop, запустить существующий полный CI
вручную (workflow_dispatch), проверить интеграцию и тайминги на стенде.
Сливать merge commit, не squash/rebase, чтобы сохранить subtree ancestry.
Обновить зеркало upstream/tmr-v3 отдельно без force push.
main обновлять только после согласования.

## Следующие работы

1. Проверить весь граф зависимостей общего ядра и отделить V3-специфичные тесты.
2. Настроить отдельную CI матрицу 880G и защиту веток.
3. Проверить базовый импорт на реальных исходниках, полный CI и стенд.
4. Только затем развивать AIS, GPS и режим спасения, не меняя ядро напрямую.
