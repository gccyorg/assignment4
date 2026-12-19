# Assignment III · Звіт про розслідування

## Середовище

- Компілятор і версія: `Apple clang version 21.0.0 (clang-2100.4.1.1)`, target `arm64-apple-darwin27.2.0`
- Налагоджувач: `lldb-2103.0.34.407`
- Команди збірки й перевірки:
  - Основна програма: `c++ -std=c++17 -g -O0 -Wall -Wextra -pedantic main.cpp job.cpp planner.cpp report.cpp diagnostics.cpp -o print_queue`
  - Тести: `c++ -std=c++17 -g -O0 -Wall -Wextra -pedantic tests.cpp job.cpp planner.cpp report.cpp diagnostics.cpp -o tests && ./tests`
  - UBSan: `clang++ -std=c++17 -g -O1 -fsanitize=undefined -fno-sanitize-recover=undefined main.cpp job.cpp planner.cpp report.cpp diagnostics.cpp -o print_queue_ubsan && ./print_queue_ubsan bulk`

## Дефекти

| № | Сценарій або назва тесту | Очікувано | Фактично до | Першопричина і виправлення | Результат після |
| --- | --- | --- | --- | --- | --- |
| 1 | `busy`, `test_validation_boundaries` (`Job 203`: `pages=1, copies=50`) | `valid_job` повертає `true`; завдання `203` не потрапляє в `invalid` (`1–50` копій включно) | `WARN event=invalid_job job_id=203 reason=limits`, `Invalid: 203`; `valid_job` повертає `false` | У `job.cpp:5` перевірка `job.copies < 50` виключала верхню межу `50`. Виправлення: замінено `< 50` на `<= 50`. | `valid_job` повертає `true`, `Invalid:` порожній, `test_validation_boundaries` проходить |
| 2 | `busy`, `test_sheets_math` (`Job 202`: `pages=3, copies=2, duplex=true`) | `required_sheets == 4` (`ceil(3/2) * 2 = 4`, для `5×2` — `6`, для `1×1` — `1`) | `required_sheets == 2` (`INFO event=job_scheduled job_id=202 sheets=2`), через що помилково вліз `201` і відклався `204` | У `job.cpp:10` для `duplex` використовувалося цілочисельне ділення `job.pages / 2`, яке округляє вниз замість округлення вгору для однієї копії. Виправлення: замінено на `((job.pages + 1) / 2) * job.copies`. | `Job 202` займає `4` аркуші, у `busy` `Total sheets: 5`, `Remaining sheets: 3`, `test_sheets_math` проходить |
| 3 | `busy`, `test_priority_and_budget_order` (`Job 202` `urgent` проти `201, 203, 204` `normal`) | Термінове завдання `202` розглядається перед `normal` (`201, 203, 204`) із збереженням порядку всередині пріоритету | У `busy` спочатку заплановані `201` і `204` (`normal`), а `202` (`urgent`) пішов останнім і потрапив у `Deferred: 202` | При `enum class Priority { normal, urgent }` (`normal=0, urgent=1`) компаратор у `planner.cpp:25` `left.priority < right.priority` ставив `normal` перед `urgent`. Виправлення: змінено `<` на `>` у `std::stable_sort`. | `202` розглядається першим (`scheduled: 202, 204`; `deferred: 201, 203`), `test_priority_and_budget_order` проходить |
| 4 | `bulk`, `test_large_cost_64bit` (`Job 301`: `sheets=3200`, `price=1000000`) | `cost_micros=3200000000`, `Total cost (micro-UAH): 3204000000` (коректна 64-бітна арифметика) | `cost_micros=-1094967296`, `Total cost (micro-UAH): -1090967296`; UBSan аварійно зупиняється на `report.cpp:23:46` | У `report.cpp:23` множення `job.sheets * price_per_sheet_micros` виконувалося у 32-бітному `int` (`3200 * 1000000 > INT_MAX`) до присвоєння у `std::int64_t`. Виправлення: приведено операнд через `static_cast<std::int64_t>(price_per_sheet_micros)`. | `cost_micros=3200000000`, `Total cost (micro-UAH): 3204000000`, UBSan і `test_large_cost_64bit` проходять чисто |

## Спостереження в налагоджувачі

- Вхідні дані й місце, де став помітним симптом: сценарій `busy` (`jobs = {201, 202, 203, 204}`, бюджет `8`, ціна `200000`); симптом помітний у виводі програми — `WARN event=invalid_job job_id=203 reason=limits` та `Invalid: 203`, хоча завдання `203` (`pages=1, copies=50`) є дійсним за контрактом (`1–50` копій включно).
- Точка зупинки та перехід між модулями: зупинка на `planner.cpp:10` і крок до `planner.cpp:13` для `job.id == 203`, далі Step Into (`F7`) у функцію `valid_job` в модулі `job.cpp:5` (перехід `planner.cpp` → `job.cpp`).
- Перше неправильне значення або рішення, очікуване і фактичне: у `job.cpp:5` при `job.id == 203`, `job.pages == 1`, `job.copies == 50` умова `job.copies < 50` дала `false` (фактично `valid_job` повернула `false` і завдання пішло в `invalid`), тоді як за контрактом очікувалося `true`.

## Цільовий лог

- Один запис і гіпотеза, яку він перевіряє:
  - Запис у `planner.cpp:31` (`consider_job`): `DEBUG event=job_considered job_id=<id> priority=<urgent|normal> sheets=<n> remaining_sheets=<rem>` (наприклад, для `busy`: `DEBUG event=job_considered job_id=202 priority=urgent sheets=4 remaining_sheets=8`).
  - Гіпотеза: дозволяє безпосередньо перевірити порядок розгляду пріоритетів (`urgent` перед `normal`), обчислену кількість аркушів (`sheets` для двостороннього друку) та залишок бюджету перед рішенням `scheduled`/`deferred`.
- Назви тестів для `debug`, `info` і `off`: `test_diagnostics_levels` у `tests.cpp` (перевіряє наявність `DEBUG event=job_considered` у `LogLevel::debug`, його відсутність у `LogLevel::info` при збереженні `INFO`, тишу у `LogLevel::off`, а також ідентичність `Plan` і тексту `render_report` для всіх трьох рівнів).

## Перевірка UBSan

- Команда запуску:
  ```sh
  clang++ -std=c++17 -g -O1 -fsanitize=undefined -fno-sanitize-recover=undefined main.cpp job.cpp planner.cpp report.cpp diagnostics.cpp -o print_queue_ubsan && ./print_queue_ubsan bulk
  ```
- Повідомлення або місце зупинки в налагоджувачі, рядок і значення до виправлення:
  - Рядок: `report.cpp:23:46`; операнди: `3200 * 1000000` (тип `int`, знакове переповнення)
  ```text
  report.cpp:23:46: runtime error: signed integer overflow: 3200 * 1000000 cannot be represented in type 'int'
  SUMMARY: UndefinedBehaviorSanitizer: undefined-behavior report.cpp:23:46
  zsh: abort      ./print_queue_ubsan bulk
  ```
- Результат повторного запуску після виправлення: програма завершилася нормально без помилок UBSan (код завершення `0`):
  ```text
  Job 301 | sheets=3200 | cost_micros=3200000000
  Job 302 | sheets=4 | cost_micros=4000000
  Deferred:
  Invalid:
  Total sheets: 3204
  Remaining sheets: 796
  Total cost (micro-UAH): 3204000000
  ```

## Фінальна перевірка

- Команда тестів: `c++ -std=c++17 -g -O0 -Wall -Wextra -pedantic tests.cpp job.cpp planner.cpp report.cpp diagnostics.cpp -o tests && ./tests`
  - Результат: компіляція без попереджень, вивід `All checks passed`, код завершення `0`.
- Додаткова перевірка тестів під UBSan: `clang++ -std=c++17 -g -O1 -fsanitize=undefined -fno-sanitize-recover=undefined tests.cpp job.cpp planner.cpp report.cpp diagnostics.cpp -o tests_ubsan && ./tests_ubsan`
  - Результат: `All checks passed`, код завершення `0`.
- Перевірка сценаріїв `demo`, `busy --debug`, `bulk` та `./print_queue_ubsan bulk`: усі виводи відповідають контракту, код завершення `0`.
