# ПЭ-5400УФ · прошивка 3.17.0

Renode исполняет 65 119 байт оригинального `PRODUCT_UV_5400_RU.bin` с адреса `CODE:0000`. Сценарий проверки проходит самодиагностику с виртуальными нажатиями клавиши, достигает основного цикла `0x5540` и проверяет UART и снимок LCD.

## Запуск

В Windows нужны Python 3.10+, Renode и компилятор C для архитектуры Renode. Настольная панель использует Tkinter из поставки Python. Скрипт находит MSVC через Visual Studio Installer. При установленном GCC можно указать его через переменную `CC`. Проверено на Renode 1.16.0 и MSVC x64.

```powershell
python -m emulator.run_renode --lcd
python -m emulator.run_renode --verify
python -m emulator.run_renode --verify-board
python -m emulator.run_renode --verify-panel
python -m unittest discover -s tests -v
```

Отчёт проверки в `build/renode.log` заканчивается маркером `PE5400_VERIFY_OK`. В `build/exchanges.json` сохранены ответы UART с окончаниями строк, в `build/xdata.csv` — обращения к внешней памяти, в `build/executed_addresses.txt` — адреса исполненных инструкций.

`--verify-board` включает модели АЦП, фильтра и механических приводов. Сценарий меняет отсчёт АЦП с 16000 на 32123, устанавливает 540 нм, переключает фильтр и сверяет ответы оригинальной прошивки. [Трасса платы](analysis/renode/board_exchanges.json) · [Карта платы 60050B по фотографиям](analysis/pcb_60050b.md)

Целевой аппаратный слой W78E516DDG собирается через `python -m tools.build_w78` и проходит сценарий `python -m emulator.run_renode --verify-bsp`. В мониторе `pe_fram_save` и `pe_fram_load` работают со снимками F-RAM. [Целевая сборка, данные F-RAM и вход в обновление UART](analysis/w78_bringup.md)

Чтобы открыть монитор Renode, запустите `python -m emulator.run_renode`. В мониторе доступны команды:

```text
pe_boot
pe_read
pe_uart "connect" "6"
pe_uart "gettype" "6"
pe_uart "getsoftver" "6"
sysbus.mcs51 State
pe_lcd "lcd.bin"
```

`pe_boot` продвигает виртуальное время и подаёт нажатия через матрицу клавиатуры. `pe_read` выводит накопленные байты UART. `pe_uart` добавляет `CR`, исполняет указанное число секунд виртуального времени и показывает ответ.

Чтобы использовать расширенную плату интерактивно, перед `pe_boot` выполните `pe_board 3`. `pe_board` без аргументов показывает отсчёты и положения. `pe_adc 32123` меняет вход АЦП, а `pe_fault 8` задаёт виртуальное заклинивание привода длины волны.

## Редактируемый двойник на C

```powershell
python -m firmware_reconstruction.panel_app
```

Панель поддерживает режимы T/A/C/F, установку длины волны, ноль, таблицу измерений и плоский CSV. В режиме C доступны 2–9 стандартов, график и библиотека до 50 градуировок. В режиме F можно менять K и B. Настройки и градуировки сохраняются при изменении в `build/panel_settings.txt`. При необходимости укажите другой файл через `--settings`.

Чтобы проверить измерение без прибора, задайте в поле «АЦП» число 100 и примените его. В режиме A откройте «Меню» и подтвердите запись темнового отсчёта. Затем задайте 30100, примените его и нажмите «Ноль». Отсчёт образца 15100 даст 0,301 A или 50,0 %T. [Экран градуировки](analysis/panel_preview.png) · [Контроллер на C](firmware_reconstruction/pe5400_panel.c)

```powershell
python -m firmware_reconstruction.run_twin --command connect --command getwl --command "swl 540" --command getwl --command "setfilter 2" --command ":state"
```

Логику команд, состояния и фотометрию можно менять в [pe5400_twin.c](firmware_reconstruction/pe5400_twin.c). Программа работает через stdin/stdout без Renode, оригинального BIN и прибора. Команды `:adc`, `:dark`, `:measure`, `:state` и `:fault` относятся к консоли двойника. [Покрытие команд и проверка совместимости](analysis/board_and_twin.md)

## COM-порт и терминал

Для COM-порта нужен `pyserial`. Терминал работает на 115200 8N1. COM5 и COM6 в примерах заменяются на имена портов прибора и виртуальной панели.

```powershell
python -m firmware_reconstruction.run_twin --ports
python -m firmware_reconstruction.run_twin --port COM5
python -m firmware_reconstruction.run_twin --port COM5 --command connect --command gettype --command getwl --command quit
python -m firmware_reconstruction.panel_app --com COM6
```

`run_twin --port` подключается к прибору как терминал ПК. `panel_app --com` предоставляет CLI виртуального прибора внешнему терминалу. Ручные команды в окне панели и команды по COM используют одно состояние. При записи измерения клавишей «Ввод / Старт» результат появляется в терминале панели и уходит на открытый COM-порт. [Формат и сверка с оригиналом](analysis/panel_and_bench.md#терминальный-вывод-измерений)

`run_twin --port COM5 --enter-update` выполняет `connect`, сверяет идентификацию и посылает штатный `ud`. Приём файла зависит от LDROM прибора. [Вход в обновление](analysis/w78_bringup.md#обновление-через-uart)

## Опорные трассы

`--verify-panel` записывает цикл A → C → F → T → A на оригинале. `--verify-board` пишет трассы ADC, фаз приводов и датчиков в `build/*.csv`. Для просмотра временных диаграмм выполните `python -m tools.export_board_trace build/adc_trace.csv --vcd build/adc_trace.vcd`. [Отчёт по панели и трассам](analysis/panel_and_bench.md)

## Где редактировать код и надписи

| Назначение | Файл |
|---|---|
| Диагностический образ для W78E516DDG и его ответы UART | [probe.c](firmware_reconstruction/w78e516/probe.c) |
| Драйверы платы и вход в ISP | [board.c](firmware_reconstruction/w78e516/board.c), [board.h](firmware_reconstruction/w78e516/board.h) |
| Чтение настроек оригинала из F-RAM | [settings.c](firmware_reconstruction/w78e516/settings.c) |
| Фотометрия и ответы CLI настольного двойника | [pe5400_twin.c](firmware_reconstruction/pe5400_twin.c) |
| Переходы между режимами, градуировки и формат строк измерений | [pe5400_panel.c](firmware_reconstruction/pe5400_panel.c) |
| Надписи настольной панели | [panel_app.py](firmware_reconstruction/panel_app.py), словари `NAMES`, `UNITS`, `MENUS` и `STATUS_TEXT`. Подписи кнопок и полей находятся рядом с виджетами в том же файле |
| Надписи окна Renode | [lcd_app.py](emulator/lcd_app.py). Пиксели внутри экрана создаёт запущенный BIN |
| Ресурсы оригинального LCD | [Таблица надписей BIN](analysis/disassembly/lcd_strings.csv) и [адреса графических ресурсов](analysis/reconstruction.md#ресурсы-lcd) |

Целевая сборка использует расширения SDCC для 8051. При разборе в IntelliSense подключаются объявления из [intellisense.h](firmware_reconstruction/w78e516/intellisense.h). В SDCC используется его штатный заголовок `8051.h`. [Предопределённые макросы IntelliSense](https://learn.microsoft.com/ru-ru/cpp/preprocessor/predefined-macros?view=msvc-170)

## Дизассемблирование и обратная сборка

- [Листинг MCS‑51](analysis/disassembly/firmware.asm) и [индекс функций](analysis/disassembly/functions.csv).
- [Псевдокод старта](analysis/disassembly/pseudocode/application_start.c), [основного цикла](analysis/disassembly/pseudocode/main_enter.c) и [разбора UART](analysis/disassembly/pseudocode/parse_cli.c).
- [Таблица 31 команды](analysis/disassembly/cli_commands.csv), [перекрёстные ссылки](analysis/disassembly/cross_references.csv) и [сверка с трассой](analysis/disassembly/verification.json).
- [Исходник A51 для побайтовой сборки](firmware_reconstruction/product_uv_5400_ru.a51) и [разбор адресов, платы и границ модели](analysis/reconstruction.md).

Воспроизведение в PowerShell:

```powershell
python -m emulator.run_renode --verify
powershell.exe -NoProfile -File tools/disassemble.ps1
python -m tools.reconstruct --export
python -m tools.reconstruct --verify
```

Скрипт дизассемблирования принимает `-GhidraHome` или `GHIDRA_HOME`. По умолчанию он ищет Ghidra в `.toolchain` соседнего проекта ЭКРОС‑5300ВИ. Проверено с Ghidra 12.0.4 и Java 21. Команда сборки читает A51 и записывает `build/PRODUCT_UV_5400_RU.rebuilt.bin`. Проверка требует совпадения SHA‑256 с оригиналом.

## Экран

`--lcd` открывает окно с живым LCD **128 × 64** оригинального BIN. Пиксели берутся из 1024 байт буфера `XDATA:385F–3C5E`. Масштаб меняется целыми кратными, а «Снимок PNG» сохраняет кадр размером 128 × 64.

Нажмите «Завершить запуск», чтобы пройти самодиагностику. Девять кнопок в окне передают нажатия в матрицу оригинала. F1–F5 вызывают «Режим», «Меню», «Переход λ», «Ноль» и «Печать / удалить». Enter, Esc и стрелки управляют выбором и вводом. «Режим» переключает A → C → F → T → A. Флажок «Время» управляет автоматическим продвижением виртуального времени. [Координаты клавиш](analysis/panel_and_bench.md#клавиатура-оригинала)

Заставка и нижние панели режимов T/A/C/F найдены в BIN как битовые карты. Замену заставки и панели A проверили запуском отдельного образа в Renode. [Адреса ресурсов](analysis/reconstruction.md#ресурсы-lcd) · [Изменённый экран A](analysis/renode/lcd_layout_demo_a.png)

![Заставка ЭКРОС из буфера оригинальной прошивки](analysis/renode/lcd_logo.png)

![Основной экран виртуального прибора с сообщением об ошибке длины волны](analysis/renode/lcd_main.png)

Для преобразования нового дампа используйте `python -m tools.render_lcd lcd.bin lcd.png`. Кадр с «λ:Ошибка» получен в исходном профиле с пассивными входами. В расширенном профиле оригинальная прошивка показывает 540,0 нм после команды `swl 540`. [Кадр расширенного профиля](analysis/renode/lcd_board_540.png)
