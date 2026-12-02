# Проверка на Ubuntu — вариант 3

Оба варианта собирались с нуля в чистых официальных Docker-образах Ubuntu, без Windows/WSL-библиотек и без предустановленного Qt. Установлены зависимости через `setup-ubuntu.sh`, затем запущены `build.sh` и `run.sh tests`. Сборка — Release, C++17, системный Qt из apt.

| Система | Qt | Сборка | core_tests | gui_tests |
|---|---|---|---|---|
| Ubuntu 22.04 LTS | 6.2.4 | Успешна | Пройден | Пройден |
| Ubuntu 24.04 LTS | 6.4.2 | Успешна | Пройден | Пройден |

Фактические журналы: [22.04](ubuntu-22.04-tests.txt), [24.04](ubuntu-24.04-tests.txt). Проверка выполнена 02.12.2026. GUI-тест рендерит настоящие Qt Widgets через offscreen и проверяет обмен станции/эмулятора через UDP. Это не проверка конкретного экрана ноутбука; для показа запускайте `./demo.sh` из обычного графического терминала Ubuntu, без sudo.

GitHub Actions повторяет установку, сборку и тесты на Ubuntu 22.04 и 24.04 при push / pull request. Скрипты запуска не содержат Windows-путей и определяют расположение репозитория относительно своего файла. В Git сохранены executable-права скриптов и LF-окончания строк.

## На ноутбуке

```bash
git clone https://github.com/4ereshkin/Practical_06_SafeProtocolStation.git
cd Practical_06_SafeProtocolStation
./setup-ubuntu.sh
./build.sh
./run.sh tests
./demo.sh
```

Станцию и эмулятор также можно запускать по отдельности командой `./run.sh station` / `./run.sh simulator`.

Если в сессии Wayland Qt сообщает, что не найден платформенный плагин, установите `sudo apt install qt6-wayland` либо используйте XWayland: `QT_QPA_PLATFORM=xcb ./demo.sh`. Переменная `QT_QPA_PLATFORM=offscreen` предназначена для тестов; перед показом она не должна быть установлена.

Сведения о системных пакетах: [qt6-base-dev в Ubuntu 22.04](https://packages.ubuntu.com/jammy-updates/qt6-base-dev).

Проверяется основная часть и только дополнительные варианты №3 всех четырёх заданий. Сценарии GUI: регистрация до телеметрии, цвета режимов, карантин 10 с, подтверждённая специальная команда RTL и пробы восстановления.
