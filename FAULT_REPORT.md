# Assignment III · Звіт про розслідування

## Середовище

- **ОС:** Windows 11 Pro 10.0.22631, x64.
- **Компілятор:** MSVC 19.51.36248 for x64 (Visual Studio Community 2026, 18.7), C++17. Обидві програми збираються з `/W4` без попереджень.
- **Компілятор для UBSan:** clang 23.1.7 (`x86_64-pc-windows-msvc`), офіційна портативна збірка LLVM `clang+llvm-23.1.7-x86_64-pc-windows-msvc`. Запускається з Developer PowerShell for VS 2026, тож заголовки й CRT беруться з MSVC, а компонує `lld-link` з тієї ж збірки LLVM.
- **Налагоджувач:** налагоджувач Visual Studio 2026, той самий рушій, що показує вікна Locals, Watch і Call Stack. Для відтворюваності сеансом керує скрипт `evidence/vs_trace.ps1` через DTE-автоматизацію. Скрипт відкриває окремий екземпляр VS з `/debugexe`, ставить точки зупинки з файлу сеансу `evidence/*.psd1`, а значення виразів і стек викликів записує у `evidence/debugger_*.txt`.
- **Команди збірки й перевірки** (корінь репозиторію, Developer PowerShell for VS):

```powershell
cl /nologo /std:c++17 /EHsc /Zi /Od /W4 main.cpp job.cpp planner.cpp report.cpp diagnostics.cpp /Fe:print_queue.exe
cl /nologo /std:c++17 /EHsc /Zi /Od /W4 tests.cpp job.cpp planner.cpp report.cpp diagnostics.cpp /Fe:tests.exe
.\tests.exe; "exit=$LASTEXITCODE"
.\print_queue.exe demo
.\print_queue.exe busy --debug
.\print_queue.exe bulk
```

### Відтворення стану до й після

Кожен крок розслідування є окремим комітом. Будь-який стан збирається тими самими командами після `git switch --detach <коміт>`. Зручніше покласти стан до виправлень поруч окремою робочою копією: тоді скрипти з `evidence/` беруться з поточної гілки.

```powershell
git worktree add ..\print_queue_before 246d1d3
Push-Location ..\print_queue_before
cl /nologo /std:c++17 /EHsc /Zi /Od /W4 main.cpp job.cpp planner.cpp report.cpp diagnostics.cpp /Fe:print_queue.exe
cl /nologo /std:c++17 /EHsc /Zi /Od /W4 tests.cpp job.cpp planner.cpp report.cpp diagnostics.cpp /Fe:tests.exe
.\tests.exe; "exit=$LASTEXITCODE"    # 20 check(s) failed, exit=1
Pop-Location
# після всіх перевірок: git worktree remove ..\print_queue_before
```

Перевірено, що рецепт відтворює докази. Повторний сеанс налагоджувача на такій копії дав стенограму, ідентичну `evidence/debugger_busy_before.txt`: 162 рядки, відрізняється лише PID devenv.

| Коміт | Зміна | Результат `tests.exe` |
| --- | --- | --- |
| `95a2621` | Початковий проєкт, як видано | базові тести проходять, дефекти не виявлено |
| `7ed0ad2` | Регресійні й граничні тести `[D1]`–`[D4]` | 20 перевірок падають |
| `246d1d3` | Цільовий DEBUG-запис `job_considered` і тест рівнів логування | 20 падають, `[LOG]` проходять |
| `aa3cb62` | Записи налагоджувача до виправлень (код як у `246d1d3`) | 20 падають |
| `8ef649d` | Виправлення 1: межа копій | 14 падають |
| `32bbd16` | Виправлення 2: аркуші duplex | 6 падають |
| `6b2d85a` | Виправлення 3: черговість | 3 падають |
| `89010d5` | Виправлення 4: 64-бітна вартість | проходять усі перевірки (51) |
| `d5f60be` | Записи налагоджувача й вивід тестів після виправлень | проходять усі |
| останній на `main` | Цей звіт, докази UBSan до й після | проходять усі |

Повний вивід тестів до виправлень (`246d1d3`) збережено в `evidence/tests_before.txt`, після — в `evidence/tests_after.txt`.

### Сценарії до й після

| Сценарій | До виправлень (`246d1d3`) | Після виправлень (`89010d5`) |
| --- | --- | --- |
| `demo` | заплановано 101 і 102, `Invalid: 103`, 8 аркушів, залишок 2, 1600000 | без змін: це вже відповідало README |
| `busy` | `Job 201` (6) і `Job 204` (1), `Deferred: 202`, `Invalid: 203`, 7 аркушів, залишок 1, 1400000 | `Job 202` (4) і `Job 204` (1), `Deferred: 201 203`, `Invalid:` порожній, 5 аркушів, залишок 3, 1000000 |
| `bulk` | `Job 301 ... cost_micros=-1094967296`, `Total cost (micro-UAH): -1090967296` | `cost_micros=3200000000`, `Total cost (micro-UAH): 3204000000` |

## Дефекти

| № | Сценарій або назва тесту | Очікувано | Фактично до | Першопричина і виправлення | Результат після |
| --- | --- | --- | --- | --- | --- |
| 1 | `busy`, завдання 203: 1 сторінка × 50 копій. Тести `test_job_limits_are_inclusive` і `test_fifty_copies_from_plan_to_report`, наприклад `[D1] 50 copies is valid` і `[D1] 50-copy job is scheduled` | Дійсні 1–50 копій включно. Завдання на 50 копій проходить валідацію, а в `busy` 203 відкладається через бюджет | `valid_job` повертає `false` (`valid_copies = false` при `copies = 50`), 203 потрапляє в `Invalid`. Падає 6 перевірок `[D1]` | `job.cpp:5`: строга нерівність `job.copies < 50` виключає верхню межу. Виправлено на `job.copies <= 50` (`8ef649d`) | Усі `[D1]` проходять. У `busy` список `Invalid` порожній, 203 у `Deferred` |
| 2 | `busy`, завдання 202: 3 сторінки × 2 копії, duplex. Приклад з README: 5 сторінок × 2 копії. Тести `test_duplex_rounds_each_copy` і `test_duplex_from_plan_to_report`, наприклад `[D2] duplex 5 pages x 2 copies = 6 sheets` | Аркуші = ⌈сторінки / 2⌉ × копії: 5 × 2 → 6, 3 × 2 → 4, 1 × 50 → 50 | Виходить 5, 3 і 25 аркушів. Завдання на 6 аркушів «вміщається» в бюджет 5. Падає 8 перевірок `[D2]` | `job.cpp:10–11`: округлювалася сума сторінок усіх копій `(pages * copies + 1) / 2`, ніби копії ділять аркуш. Тепер `sheets_per_copy = duplex ? (pages + 1) / 2 : pages`, а результат `sheets_per_copy * copies` (`32bbd16`) | Усі `[D2]` проходять. У `busy` 202 займає 4 аркуші |
| 3 | `busy`: термінове 202 надходить другим. Тести `test_urgent_first_and_stable` і `test_urgent_from_plan_to_report` | Порядок розгляду 202, 201, 203, 204, у тесті 42, 44, 41, 43. Термінове завдання отримує папір першим | Розгляд 201, 204, 202, тому 202 потрапляє в `Deferred`. У тесті порядок 41, 43, 42, 44. Падає 2 перевірки `[D3]` | `planner.cpp:25`: компаратор `left.priority < right.priority` при `enum class Priority { normal, urgent }` (`normal = 0 < urgent = 1`) ставить звичайні завдання першими. Тепер `left.priority == Priority::urgent && right.priority != Priority::urgent`. Це не залежить від порядку перелічувачів у заголовку, а `stable_sort` зберігає порядок надходження (`6b2d85a`) | `[D3]` проходять. Після виправлень 1–3 наскрізний звіт `busy` збігається з очікуваним |
| 4 | `bulk`, завдання 301: 80 × 40 = 3200 аркушів за ціною 1 000 000. Тести `test_cost_uses_64_bits` і `test_bulk_from_plan_to_report` | Вартість 3 200 000 000, підсумок 3 204 000 000. Максимум за контрактом: 5000 × 1 000 000 = 5 000 000 000 | Виходить −1 094 967 296 і −1 090 967 296. UBSan: `signed integer overflow` у `report.cpp:23`. Падає 3 перевірки `[D4]`, межа 2147 × 1 000 000 ще проходить | `report.cpp:23`: добуток `int * int` переповнюється ще до перетворення в `std::int64_t`. Знакове переповнення є UB. Тепер `static_cast<std::int64_t>(job.sheets) * price_per_sheet_micros` (`89010d5`) | `[D4]` проходять, `bulk` друкує правильні суми, збірка з UBSan завершується нормально |

Наскрізний тест `[D1][D2][D3] busy scenario from plan to report` проходить лише після трьох перших виправлень. Він порівнює повний текст звіту, тож перевіряє й формат.

Додаткові граничні тести не пов'язані з дефектами й проходять до і після виправлень. Вони фіксують контракт:

- `test_budget_edges`: розгляд триває після відкладення, порядок `deferred` відповідає порядку розгляду, точне вміщення лишає 0, бюджет 0 відкладає все, підсумки враховують лише заплановані завдання.
- `test_demo_from_plan_to_report`: звіт `demo` з README.
- Межі сторінок 1, 100, 101 і від'ємна кількість сторінок у `test_job_limits_are_inclusive`.

Базові тести `test_small_job` і `test_bad_job_and_exact_budget` збережено без змін.

## Спостереження в налагоджувачі

**Симптом:** у `busy` термінове завдання 202 опиняється в `Deferred`, а підсумки 7 / 1 / 1400000 замість 5 / 3 / 1000000.

Сеанс `evidence/busy.psd1` записано в `evidence/debugger_busy_before.txt` (збірка MSVC `/Zi /Od` коду з `246d1d3`, номери рядків відповідають цьому коміту). Щоб повторити, візьміть робочу копію `..\print_queue_before` з попереднього розділу:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File evidence\vs_trace.ps1 -Exe ..\print_queue_before\print_queue.exe -Arguments busy -Session evidence\busy.psd1 -SourceDir ..\print_queue_before -Out evidence\debugger_busy_before.txt
```

Ці самі точки можна поставити і вручну у VS: **File → Open → Project/Solution →** `print_queue.exe`, у властивостях задати аргумент `busy` і дивитися значення у вікнах Locals, Watch та Call Stack.

- **Вхідні дані** (`main.cpp:76`, зупинка 1). Бюджет 8. Завдання: 201 (6 сторінок × 1, normal), 202 (3 × 2, duplex, urgent), 203 (1 × 50, normal), 204 (1 × 1, normal).
- **Де видно симптом** (`main.cpp:77`, зупинка 19, одразу після повернення з `make_plan`). Тут `plan.scheduled = {201: 6, 204: 1}`, `plan.deferred = {202}`, `plan.invalid = {203}`, `plan.remaining_sheets = 1`. Далі `summarize` і `render_report` лише відображають цей план.
- **Перехід між модулями** (стек на зупинках 13–14). Шлях `main` [main.cpp:76] → `make_plan` [planner.cpp:57] → `consider_job` [planner.cpp:30] → `required_sheets` [job.cpp:11]. Рішення про бюджет ухвалює `consider_job` [planner.cpp:38]. Валідація: `make_plan` → `collect_valid` → `valid_job` [job.cpp:6]. Черговість: `make_plan` [planner.cpp:55] → `prioritize` → `std::stable_sort` → компаратор [planner.cpp:25].
- **Перше рішення, що розійшлося з контрактом.** Для симптому «202 відкладено» це компаратор у `planner.cpp:25`.
  - Зупинка 7: `left = 202 (urgent)`, `right = 201 (normal)`, `left.priority < right.priority = false`. За контрактом термінове завдання йде перед звичайним, тож очікувалося `true`.
  - Зупинка 10: `left = 204 (normal)`, `right = 202 (urgent)`, результат `true` замість очікуваного `false`, тому 204 переміщено перед 202.
  - Зупинка 12, після сортування: `valid = [201, 204, 202]` замість `[202, 201, 204]`.
- **Інші неправильні значення в тому самому сценарії.**
  - `job.cpp:11` для 202: `total_pages = 6`, тому `required_sheets` повертає 3 замість ⌈3/2⌉ × 2 = 4.
  - `planner.cpp:38`: `sheets = 3`, `remaining_sheets = 1`, завдання відкладено.
  - Окремий симптом: `job.cpp:6` для 203 при `copies = 50` дає `valid_copies = false` замість `true`.
- **Після виправлень** (`evidence/debugger_busy_after.txt`, сеанс `evidence/busy_after.psd1`).
  - Для 203 `valid_copies = true`.
  - Після сортування `valid = [202, 201, 203, 204]`.
  - Для 202 `sheets_per_copy = 2`, `sheets = 4`, `remaining_sheets = 8`, завдання заплановано.
  - На `main.cpp:77`: `scheduled = {202: 4, 204: 1}`, `deferred = {201, 203}`, `invalid = {}`, `remaining_sheets = 3`.

**Додатково, `bulk`** (`evidence/bulk.psd1`, записи `evidence/debugger_bulk_before.txt` і `evidence/debugger_bulk_after.txt`). План від `planner` правильний: на `main.cpp:77` завдання 301 має 3200 аркушів, ціна 1 000 000. Перше неправильне значення виникає в модулі звіту. У `summarize` [report.cpp:24, стек `summarize ← main`] `cost = -1094967296`, хоча `(long long)job.sheets * price_per_sheet_micros = 3200000000`. На `main.cpp:78` `report.total_cost_micros = -1090967296`. Після виправлення `cost = 3200000000`, а `total_cost_micros = 3204000000`.

## Цільовий лог

- **Запис** (`planner.cpp:31–37`, у `consider_job` перед рішенням про бюджет):
  `DEBUG event=job_considered job_id=<ID> priority=<urgent|normal> pages=<n> copies=<n> duplex=<0|1> sheets=<n> remaining=<n>`
- **Гіпотеза.** Завдання 202 відкладається з однієї з причин: (а) планувальник розглядає його після звичайних завдань; (б) `required_sheets` неправильно рахує аркуші для duplex; (в) порівняння з бюджетом хибне. Порядок записів показує черговість розгляду, поля `pages`, `copies`, `duplex` і `sheets` — обчислення аркушів, а `remaining` — залишок у момент рішення.
- **До виправлень** (`.\print_queue.exe busy --debug`, коміт `246d1d3`, stderr):

```text
WARN event=invalid_job job_id=203 reason=limits
DEBUG event=job_considered job_id=201 priority=normal pages=6 copies=1 duplex=0 sheets=6 remaining=8
INFO event=job_scheduled job_id=201 sheets=6
DEBUG event=job_considered job_id=204 priority=normal pages=1 copies=1 duplex=0 sheets=1 remaining=2
INFO event=job_scheduled job_id=204 sheets=1
DEBUG event=job_considered job_id=202 priority=urgent pages=3 copies=2 duplex=1 sheets=3 remaining=1
INFO event=job_deferred job_id=202 reason=budget
```

  Висновок: (а) підтверджено, термінове 202 розглядається останнім; (б) підтверджено, для 3 сторінок × 2 копії duplex виходить `sheets=3` замість 4; (в) спростовано, для цих даних відкладення при `3 > 1` правильне.
- **Після виправлень** (`89010d5`):

```text
DEBUG event=job_considered job_id=202 priority=urgent pages=3 copies=2 duplex=1 sheets=4 remaining=8
INFO event=job_scheduled job_id=202 sheets=4
DEBUG event=job_considered job_id=201 priority=normal pages=6 copies=1 duplex=0 sheets=6 remaining=4
INFO event=job_deferred job_id=201 reason=budget
DEBUG event=job_considered job_id=203 priority=normal pages=1 copies=50 duplex=0 sheets=50 remaining=4
INFO event=job_deferred job_id=203 reason=budget
DEBUG event=job_considered job_id=204 priority=normal pages=1 copies=1 duplex=0 sheets=1 remaining=4
INFO event=job_scheduled job_id=204 sheets=1
```

- **Тест** `test_debug_record_by_level` (`tests.cpp`) запускає той самий план на трьох рівнях:
  - `[LOG] debug level writes job_considered with ID and data`: точний текст журналу на рівні `debug`;
  - `[LOG] info level has no job_considered record` і `[LOG] info level keeps INFO records`: рівень `info`;
  - `[LOG] off level stays silent`: на рівні `off` потік порожній;
  - `[LOG] log level does not change plan or report`: текст звіту однаковий на всіх рівнях.

  Окремо перевірено програму: stdout у `busy`, `busy --info` і `busy --debug` збігається, а без прапорця stderr порожній.

## Перевірка UBSan

Обидва запуски зібрано clang 23.1.7 у Developer PowerShell for VS 2026: «до» — з коду `246d1d3`, «після» — з коду `89010d5`. Код брався знімками `git archive <коміт>` в окремі теки; робоча копія `..\print_queue_before` з рецепту вище містить той самий код. Повний вивід лежить у `evidence/ubsan_before.txt` і `evidence/ubsan_after.txt`, зупинки в налагоджувачі — у `evidence/debugger_ubsan_trap_before.txt` і `evidence/debugger_ubsan_trap_after.txt`. MSVC такої перевірки не має: у збірці `cl /Od` переповнення мовчки дає −1094967296.

- **Команда запуску** (з README для Windows, режим зупинки на знаковому переповненні). `clang++` береться з теки `bin` портативної збірки LLVM, доданої до `PATH`. Компілювати й запускати треба в `..\print_queue_before` для стану «до» або в корені репозиторію для стану «після»:

```powershell
clang++ -std=c++17 -g -gcodeview '-Wl,/DEBUG' -O0 -fsanitize=signed-integer-overflow -fsanitize-trap=signed-integer-overflow main.cpp job.cpp planner.cpp report.cpp diagnostics.cpp -o print_queue_ubsan.exe
.\print_queue_ubsan.exe bulk; "exit=$LASTEXITCODE"
```

  Зупинку в налагоджувачі VS записує така команда з кореня репозиторію:

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File evidence\vs_trace.ps1 -Exe ..\print_queue_before\print_queue_ubsan.exe -Arguments bulk -Session evidence\ubsan_trap.psd1 -SourceDir ..\print_queue_before -Out evidence\debugger_ubsan_trap_before.txt
```

  Додатково запущено команду з README для Linux/macOS з повним рантаймом UBSan. На Windows його дає `clang_rt.ubsan_standalone` із LLVM, а попередження `LNK4217` під час компонування рантайму з CRT нешкідливі:

```powershell
clang++ -std=c++17 -g -O1 -fsanitize=undefined -fno-sanitize-recover=undefined main.cpp job.cpp planner.cpp report.cpp diagnostics.cpp -o print_queue_ubsan_rt.exe
.\print_queue_ubsan_rt.exe bulk
```

- **До виправлення** (`246d1d3`):
  - **Режим зупинки без налагоджувача.** Процес завершується винятком `0xC000001D` (`STATUS_ILLEGAL_INSTRUCTION`, код −1073741795), звіт не друкується.
  - **У налагоджувачі VS** (`evidence/debugger_ubsan_trap_before.txt`) зупинка має причину «unhandled exception» у `summarize`, стек `summarize [report.cpp:23] ← main [main.cpp:77]`.
    - Перший кадр із кодом проєкту: `summarize`, рядок `report.cpp:23`: `const std::int64_t cost = job.sheets * price_per_sheet_micros;`.
    - Значення операндів: `job.sheets = 3200`, `price_per_sheet_micros = 1000000` (`job.id = 301`). Точний добуток `(long long)job.sheets * price_per_sheet_micros = 3200000000` більший за `INT_MAX = 2147483647`. `report.total_cost_micros = 0`, бо обробляється перший рядок.
    - За адресою `@rip` лежать байти `67 0F B9 40 0C`, тобто `ud1l 12(%eax), %eax`: так clang реалізує пастку. Код 12 (`0x0C`) clang 23.1.7 генерує саме для переповнення множення. Це перевірено на окремому прикладі: для `+` код 0, для `-` код 21.
  - **Повний рантайм** завершується з кодом 1 і пише:

```text
report.cpp:23:46: runtime error: signed integer overflow: 3200 * 1000000 cannot be represented in type 'int'
SUMMARY: UndefinedBehaviorSanitizer: undefined-behavior report.cpp:23:46
```

- **Після виправлення** (`89010d5`). Обидві збірки завершуються з кодом 0 і друкують правильний звіт `bulk`: `Job 301 | sheets=3200 | cost_micros=3200000000`, `Total cost (micro-UAH): 3204000000`. Повідомлень UBSan немає. У налагоджувачі програма доходить до кінця без зупинки на винятку (`evidence/debugger_ubsan_trap_after.txt`: `Program finished`).

## Фінальна перевірка

- **Команди:** дві команди `cl` з розділу «Середовище», потім `.\tests.exe; "exit=$LASTEXITCODE"`.
- **Результат** (`89010d5`, `evidence/tests_after.txt`): `All checks passed`, код завершення `0`. Виконується 14 тестових функцій і 51 перевірка: 2 базові тести, 8 тестів для дефектів (правило й шлях від плану до звіту для кожного), `test_budget_edges`, `test_debug_record_by_level`, наскрізні `test_demo_from_plan_to_report` і `test_busy_from_plan_to_report`.
- **Сценарії:** `demo`, `busy` і `bulk` друкують очікувані звіти (таблиця «Сценарії до й після»), формат звіту не змінено.
- **Заголовки:** не змінено, `git diff 95a2621 HEAD -- '*.hpp'` порожній. Робочий код змінено лише в місцях чотирьох виправлень (5 рядків у `job.cpp`, `planner.cpp` і `report.cpp`), плюс додано DEBUG-запис.
