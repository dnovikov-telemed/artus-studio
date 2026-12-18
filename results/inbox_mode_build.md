# Режим «почтового ящика» (TASK_inbox_mode.md), 18.12.2026

## 1. Как устроено
**Механизм:** скрипт PowerShell `C:\rx\tasks\inbox_watch.ps1` в своём окне «Inbox».
- Каждые `poll_sec` = 20 с он смотрит в `tasks\inbox`. Новый файл замечается не позже чем через 20 с; значение выше 50 с скрипт не принимает.
- Задание выполняет Claude Code без интерфейса: `claude.exe -p --output-format json --permission-mode dontAsk --settings tasks\inbox_permissions.json`, рабочая папка `C:\rx`. Версия Claude Code — 2.1.345.
- Текст для Claude передаётся через файл `tasks\logs\<задание>_<время>_prompt.txt`. Ответ Claude сохраняется в `tasks\logs\<задание>_<время>.json`.

Почему так, а не интерактивная сессия: интерактивную сессию нужно держать открытой с периодической проверкой. Она не переживает сон компьютера и закрытие окна, а её разрешения задаются вручную. Скрипт проще включить и выключить, а разрешения у него зафиксированы в файле.

| Что | Как |
|---|---|
| Настройки | `tasks\inbox.ini` читается при каждой проверке: `settle_task_min=15`, `settle_answer_min=2`, `poll_sec=20`, `model=` (пусто — модель по умолчанию) |
| Появление файла | Окно и уведомление Windows «TASK received: <имя>, starts at HH:MM unless held» + звук. Для ANSWER — «ANSWER received …» |
| Изменение файла | Отсчёт начинается заново: «<имя> changed - countdown restarted, starts at HH:MM» |
| Отмена до старта | Перенести файл в `tasks\hold\` → «<имя> moved to hold - will not start». Вернуть в inbox → снова «received», отсчёт с начала (считается от момента, когда файл замечен, а не от даты файла) |
| HOLD | Пустой файл `tasks\inbox\HOLD` → «Inbox on hold …», ничего не запускается. Убрать → «Inbox hold released» |
| Очередь | Одно задание за раз. Остальные ждут в inbox в порядке появления. Пока задание ждёт ответа, новое тоже не запускается |
| Ход задания | inbox → running при старте, running → done по окончании (вместе с `<имя>.result.md` и файлами ANSWER). Файлы не удаляются |
| Сообщения | «TASK started: <имя>», «TASK done: <имя>, report: <путь>», «TASK failed: <имя>: <причина>», «TASK waiting for answer: <имя> (question: …)». Каждое показывается в заголовке и строке окна (цвет), во всплывающем уведомлении Windows и со звуком: успех — два тона вверх, внимание — один, ошибка — два низких |
| Вопрос | Claude пишет `tasks\outbox\QUESTION_<задание>_<N>.md` и заканчивает строкой `TASK_QUESTION: …`. Задание остаётся в running, номер сессии хранится в `running\<задание>.state.json`. Ответ `inbox\ANSWER_<задание>_<N>.md` через 2 мин уходит в ту же сессию (`claude -p --resume <id>`). ANSWER, которого никто не ждёт, переносится в `tasks\rejected` с сообщением |
| Без автора | Задание без строки «Автор — Claude (чат …)» в первых 12 строках → `tasks\rejected\` + «TASK rejected: …» со звуком. Claude не запускается |
| Конец задания | Определяется по последней строке ответа Claude: `TASK_DONE: <отчёт>` / `TASK_FAILED: <причина>` / `TASK_QUESTION: <файл>`. Нет такой строки или Claude завершился с ошибкой → «TASK failed» |
| Журнал | `C:\rx\tasks\inbox_log.txt`: время, файл, событие. Туда же пишутся код выхода, число отказов в разрешениях, стоимость и длительность каждого запуска Claude |
| Перезапуск окна | Задание, ждущее ответа, продолжает ждать. Задание, которое выполнялось, помечается «TASK failed: the watcher was stopped while the task was running» и уходит в done: Claude закрывается вместе с окном |

**Разрешения** (`tasks\inbox_permissions.json`, режим dontAsk — всё, чего нет в списке, отклоняется без вопроса).
- Разрешено:
  - чтение, правка и запись файлов внутри `C:\rx`; Glob, Grep;
  - `py`, `python`;
  - `msbuild`, `cmd //c C:\rx\rfdc_src\build_aci.bat`, `cmd //c "C:/rx/rfdc_src/tools/*/b.bat"`;
  - git status, diff, log, show, add, commit, check-ignore, ls-files;
  - чтение и сравнение: ls, cat, head, tail, grep, wc, cmp, diff, stat, date, mkdir.
- Запрещено явно: git push, checkout, reset, restore, config; любая команда с ArtUsStudio; reg; PowerShell; поиск и загрузка из интернета; Program Files.
- Проверено пробным запуском: `git push --dry-run` отклонён, `py --version` и `git status` выполнены.
- Важно: Python — полноценный язык. Через `py` технически можно сделать то, чего нет в списке. Это ограничивают правила в CLAUDE.md (раздел «Почтовый ящик»), а не сам список.
- Цепочки команд (`a; b`, `$(…)`, `>`) отклоняются: в первом тесте так был отклонён один вызов. Поэтому в текст для Claude добавлено: команды по одной, файлы — инструментом Write, текущее время передаётся в тексте. После этого отказов 0 (selftest3).

## 2. Проверки (settle 1/1 мин; журнал тестов — `results\inbox_mode\inbox_log_tests.txt`)
| Тест | Результат |
|---|---|
| HOLD | HOLD и TASK_inbox_selftest.md положены в 19:12:13, срок старта 19:13. В 19:14:32 задание ещё лежало в inbox. HOLD убран в 19:14:54 → «hold off», старт 19:15:17 |
| Без автора | TASK_inbox_noauthor_test.md → «rejected (no author line)», `tasks\rejected\`, Claude не запускался |
| Перенос в hold | TASK_inbox_hold_test.md: «received» 19:14:54 → в hold → «moved to hold» 19:15:16. Возвращён 19:15:20, во время выполнения selftest. Новый «received» 19:15:38, старт 19:16:39, т. е. после selftest: одно задание за раз |
| Самопроверка | TASK_inbox_selftest.md: inbox → running 19:15:17 → done 19:15:38. `selftest_ok.txt` = «selftest ok 2026-12-18 19:15:24». result.md записан Claude, отказов 0, 0,23 USD, 14 с |
| Вопрос | TASK_inbox_question_test.md: старт 19:18:21, в 19:18:41 «waiting for answer», QUESTION_…_1.md в outbox (вопрос, что выяснено, варианты). Наблюдатель перезапущен в 19:19:00 → «task still waiting for answer». ANSWER_…_1.md («BETA») положен в 19:19:01, ушёл в сессию в 19:20:21 (`--resume f2fec1de…`), done 19:20:42. В `question_test_ok.txt` записано BETA |
| Ошибка при старте | При повторе selftest2 нашлась ошибка в тексте для Claude: `$(...)` в строке PowerShell. Наблюдатель остановился. Исправлено. Теперь ошибка одной проверки не останавливает окно: задание помечается failed, окно работает дальше. Задание, оставшееся в running без состояния, при перезапуске уходит в done как failed (selftest2, 19:28:22) |
| Итоговый повтор | TASK_inbox_selftest3.md: 19:29:43 → 19:30:04 done, отказов 0, время в файле 19:29:46 (`results\inbox_mode\window_selftest3.txt` — строки окна) |

- После тестов `inbox.ini` возвращён: settle_task_min=15, settle_answer_min=2. Окно наблюдателя закрыто.
- Тестовые задания лежат в `tasks\done` и `tasks\rejected` (не удалялись).
- Всплывающие уведомления: вызов WinRT в скрипте выполняется без ошибки. Увидеть их на экране в этом прогоне я не мог, потому что окно работало в фоне. Заголовок, строки окна и звук проверены по выводу.
- Команда `python` на этом компьютере не найдена (заглушка Microsoft Store), работает `py`. Это написано в тексте для Claude.

## 3. Инструкция для Дмитрия
**Включить**
1. Открыть Проводник → `C:\rx\tasks`.
2. Дважды щёлкнуть `inbox_start.bat`. Откроется чёрное окно «Inbox» со строкой «Inbox watching C:\rx\tasks\inbox (check every 20 s; settle: TASK 15 min, ANSWER 2 min)…».
3. Окно не закрывать и не сворачивать в трей — можно просто убрать вниз на панель задач. Компьютер не должен засыпать, пока ждёте заданий: во сне проверки не идут.
4. Claude из чата кладёт `TASK_*.md` в `C:\rx\tasks\inbox`. Через ≤ 20 с появится «TASK received: …, starts at HH:MM unless held» со звуком. Через 15 мин без изменений файла — «TASK started».

**Отменить или придержать**
- Одно задание: до старта перенести файл из `tasks\inbox` в `tasks\hold`. Вернуть — перенести обратно, отсчёт 15 мин начнётся заново.
- Всё сразу: создать в `tasks\inbox` пустой файл `HOLD` (Проводник → ПКМ → Создать → Текстовый документ, имя `HOLD` без .txt). Убрать — удалить HOLD.

**Ответить на вопрос**
- При «TASK waiting for answer» открыть `tasks\outbox\QUESTION_…md`.
- Ответ (сами или через Claude в чате) положить в `tasks\inbox` как `ANSWER_<то же имя>_<N>.md`. Через 2 мин задание продолжится.

**Выключить**
- Нажать Ctrl+C в окне «Inbox» или закрыть окно.
- Если в этот момент шло задание, его Claude останавливается. При следующем включении задание будет отмечено «TASK failed: the watcher was stopped …» и перенесено в done; его можно положить в inbox заново.
- Задание, ждущее ответа, после включения продолжит ждать.

**Где смотреть**
- Журнал: `C:\rx\tasks\inbox_log.txt`.
- Итог каждого задания: `tasks\done\<имя>.result.md`.
- Полный ответ Claude: `tasks\logs\<имя>_<время>.json`.
- Отклонённые задания: `tasks\rejected`.

**Изменить задержки**
- Править `tasks\inbox.ini`. Новые значения действуют со следующей проверки, перезапуск не нужен.

**Стоимость**
- Пустые тестовые задания стоили 0,19–0,31 USD за запуск (поле cost в журнале). Большие задания будут дороже.

## 4. Что ещё нужно знать
- **TASK_artus_studio_compound.md уже выполнено** в этой сессии: коммит 54a2c06, отчёт `results\artus_studio_compound_build.md`. Если Claude из чата положит его в inbox, оно выполнится второй раз. Лучше сказать Claude в чате, что его класть не нужно.
- Ограничения режима вписаны в `C:\rx\CLAUDE.md`, раздел «Почтовый ящик». Копия CLAUDE.md до правки — `CLAUDE.md.bak_20261218`.
- В git берутся только `tasks\inbox_watch.ps1`, `inbox_start.bat`, `inbox.ini`, `inbox_permissions.json` (белый список в `.gitignore`). Задания, журнал, outbox и logs в git не попадают.
- push не делался.
