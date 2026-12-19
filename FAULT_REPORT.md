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
| 1 | | | | | |
| 2 | | | | | |
| 3 | | | | | |
| 4 | | | | | |

## Спостереження в налагоджувачі

- Вхідні дані й місце, де став помітним симптом
- Точка зупинки та перехід між модулями
- Перше неправильне значення або рішення, очікуване і фактичне

## Цільовий лог

- Один запис і гіпотеза, яку він перевіряє
- Назви тестів для `debug`, `info` і `off`

## Перевірка UBSan

- Команда запуску
- Повідомлення або місце зупинки в налагоджувачі, рядок і значення до виправлення
- Результат повторного запуску після виправлення

## Фінальна перевірка

- Команда, результат повного запуску тестів і код завершення
