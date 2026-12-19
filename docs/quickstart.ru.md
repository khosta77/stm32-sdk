# Быстрый старт

## Что нужно установить

| Инструмент | Минимальная версия | Назначение |
|------------|---------------------|-----------|
| `docker` | любая свежая | Выполняет любую сборку; содержит запиненный тулчейн и FreeRTOS |
| `python` | 3.10 | Запускает `stmtool` |
| `pipx` | любая | Изолированная установка `stmtool` (рекомендуется) |
| `st-flash` | любая | Опционально, прошивка через ST-Link |

Сборка выполняется внутри Docker-образа SDK, поэтому хостовый `arm-none-eabi-gcc`
не требуется. Образ пинит `arm-none-eabi-gcc` 15.2 (GCC >= 14 обязателен для
сканирования модулей C++20). Если локальный тулчейн всё же установлен, `stmtool
doctor` предупредит, когда он старше GCC 14.

Проверить окружение:

```bash
stmtool doctor
```

## Установка `stmtool`

Предпочтительный способ — скрипт `install.sh`. Он удалит предыдущую установку,
очистит кэш SDK, поставит последний релизный тег и настроит shell completion:

```bash
./install.sh
```

Альтернативно, установка `stmtool` напрямую из его репозитория:

```bash
pipx install git+https://github.com/khosta77/stmtool.git
```

## Первый проект

```bash
stmtool project create my-blink --chip STM32F407VG
cd my-blink
```

Структура сгенерированного проекта:

```
my-blink/
  src/main.cpp        # код приложения
  CMakeLists.txt      # конфигурация сборки (только исходники + библиотеки)
  stmproject.toml     # выбор чипа и привязка к версии SDK
  .config             # конфигурация прошивки (Kconfig), из defconfig шаблона
  AGENTS.md           # инструкции для кодирующих агентов, из AGENTS.md.template
  CLAUDE.md           # содержит единственную строку @AGENTS.md
  .gitignore
```

По умолчанию используется `--template blink`: для чипов STM32F4 он
разрешается в `f4/blink`, для STM32G0 — в `g0/blink`. Каталог содержит
`f4/blink`, `f4/blink-rtos`, `f4/unit-test-demo` и `g0/blink`; у примеров с
FreeRTOS суффикс `<имя>-rtos`. Список всех шаблонов с семействами:

```bash
stmtool project templates
```

Чтобы начать с FreeRTOS-примера с двумя задачами, управляющими светодиодами
Discovery:

```bash
stmtool project create rtos-demo --chip STM32F407VG --template blink-rtos
```

Инструкции шаблона создаются всегда: `AGENTS.md` содержит текст (из
`AGENTS.md.template`, либо из устаревшего `CLAUDE.md.template` в старых SDK;
если нет ни одного — короткий файл с командами сборки и тестов), а
`CLAUDE.md` импортирует его строкой `@AGENTS.md`. Старый флаг `--with-claude`
принимается для совместимости и даёт тот же результат, что и вызов по
умолчанию. Уже созданные проекты не переписываются — добавьте файлы вручную,
если нужна такая же структура.

## Конфигурация (опционально)

Содержимое прошивки — гейты подсистем, логирование, тюнаблы FreeRTOS —
живёт в проектном файле `.config` (Kconfig). `defconfig` шаблона уже даёт
рабочий `.config`, так что этот шаг опционален. Чтобы что-то поменять,
откройте menuconfig-TUI:

```bash
stmtool config
```

Коммитьте `.config` в git — это часть проекта. Полный список опций — в
[Конфигурации](configuration.ru.md).

## Сборка

Сборка выполняется внутри Docker-образа SDK; артефакты кладутся в `out/`:

```bash
stmtool build
```

## Тесты

Запустить host-юнит-тесты SDK (переносимая логика на мок-шинах, без железа):

```bash
stmtool test
```

## Прошивка

```bash
stmtool flash --probe <stlink-serial>
```

По умолчанию используется `st-flash`; `--probe` — явный серийный номер ST-Link.
Если у вас другой программатор — переопределите через `--tool`.

## Обновление SDK позже

Каждый проект фиксирует версию SDK в `stmproject.toml`:

```toml
[sdk]
version = "develop"   # или тег, например "0.1.2"
```

Чтобы обновить кэш SDK:

```bash
stmtool sdk update                       # использует [sdk] version
stmtool sdk update --version 0.1.2       # явный тег
stmtool sdk list-versions                # доступные теги
```

## Что дальше

- Прочитать [справочник по stmtool](stmtool.md) — все команды.
- Посмотреть API [драйверов](modules/drivers.md) и [сенсоров](modules/sensors.md).
- Перед апгрейдом SDK — [заметки по апгрейду](migration.md).

## Группы проектов, приложения и QEMU (модель v0.3)

Формат манифестов v1 описан в [project-model.ru.md](project-model.ru.md).
Самостоятельный проект содержит `stmproject.toml`, `app/<имя>/`, `board/` и
опциональные `qemu/`/`boot/`. Группа добавляет `stmgroup.toml` и проекты в
`src/projects/<имя>/`, общие библиотеки — в `src/managers/`, `src/sensors/`,
`src/algorithms/`.

```bash
# самостоятельный проект (legacy одноцелевой путь сохранён)
stmtool project create demo --chip STM32F407VG --template blink
cd demo && stmtool build

# группа: два G0-приложения и F4-приложение с общей библиотекой UART-протокола
cd examples/printer/src/projects/controller
STMSDK_PATH=/path/to/stm32-sdk stmtool build --app app
STMSDK_PATH=/path/to/stm32-sdk stmtool build --app factory
stmtool config --app factory --show

cd ../display
STMSDK_PATH=/path/to/stm32-sdk stmtool qemu            # G-code через UART в QEMU
STMSDK_PATH=/path/to/stm32-sdk stmtool build --app app  # сосуществует с out/.../firmware
```

Выходы: аппаратная прошивка в `out/<app>/firmware/` (или
`out/<project>/<app>/firmware/` в группе), QEMU в
`out/<app>/qemu/<model>/` (или `out/<project>/<app>/qemu/<model>/`), общий
загрузчик в `out/boot/` или `out/<project>/boot/`. У каждого успешного
комплекта есть `manifest.json`; `stmtool flash --app <имя>` берёт BIN и адрес
из манифеста и отклоняет QEMU-артефакты.

Офлайн-проверки HIL: `python3 -m unittest discover -s tests/hil`; fixture-прогон
через `tests/hil/runner.py` (см. `tests/hil/README.md`). Локальный MCP:
`stmtool mcp serve --root .` (по умолчанию read-only, `--allow-write` для
build/flash; stdout только протокол).
