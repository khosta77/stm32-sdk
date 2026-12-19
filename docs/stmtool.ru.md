# Справочник `stmtool`

`stmtool` — Python-CLI для создания проектов, сборки прошивок и управления
кэшем SDK. С v0.2.1 это самостоятельный проект в отдельном репозитории
[`khosta77/stmtool`](https://github.com/khosta77/stmtool), устанавливается через
`pipx install git+https://github.com/khosta77/stmtool.git` (или `./install.sh`,
который пинит на последний релизный тег).

## Глобальные настройки

| Переменная | Описание |
|------------|----------|
| `STMSDK_PATH` | Явный путь к корню SDK. Перебивает поиск в кэше. |
| `STMTOOL_LANG` | Язык интерфейса: `en` (по умолчанию), `ru`. |

## Команды

### `stmtool project create`

```bash
stmtool project create <имя> --chip <чип> [--template <tpl>] [--with-claude]
```

Создать новый проект из шаблона.

| Флаг | По умолчанию | Описание |
|------|--------------|----------|
| `--chip` | обязательно | Чип STM32 в формате `STM32F4xxYZ` (например `STM32F407VG`) |
| `--template` | `blink` | Имя шаблона; ищется в семействе указанного `--chip`. См. `stmtool project templates`. |
| `--with-claude` | выкл. | Флаг совместимости; `AGENTS.md` и импорт в `CLAUDE.md` создаются всегда |

Структура созданного проекта (зависит от шаблона):

```
<имя>/
  src/main.cpp
  CMakeLists.txt
  stmproject.toml
  .config            # копия defconfig шаблона
  AGENTS.md          # из AGENTS.md.template (устаревший CLAUDE.md.template тоже читается)
  CLAUDE.md          # ровно "@AGENTS.md" + перевод строки
  .gitignore
```

Поиск шаблона учитывает семейство: `--template blink` выбирает
`templates/f4/blink` для STM32F4 и `templates/g0/blink` для STM32G0. Имена
уникальны внутри семейства; если имя есть только у другого семейства,
возвращается ошибка со списком доступных шаблонов запрошенного семейства.
FreeRTOS-примеры используют суффикс `<имя>-rtos` (`blink-rtos`). Старые SDK
с каталогами `templates/bare-metal` и `templates/freertos` продолжают
работать со своими прежними именами шаблонов.

`AGENTS.md` рендерится с подстановками `@PROJECT_NAME@`, `@STM32_CHIP@` и
`@SDK_VERSION@` из `AGENTS.md.template`, а при его отсутствии — из
устаревшего `CLAUDE.md.template`. Если у шаблона нет ни одного файла,
создаётся короткий `AGENTS.md` с фактическими командами сборки и тестов.
`CLAUDE.md` всегда содержит только одну строку `@AGENTS.md`, которую Claude
Code читает как относительный импорт. Уже созданные проекты автоматически не
обновляются.

Поле `[sdk] version` в `stmproject.toml` по умолчанию `develop`. Отредактируйте,
чтобы зафиксировать конкретный тег.

### `stmtool project templates`

```bash
stmtool project templates
```

Показать все доступные шаблоны с семейством, категорией и описанием.
В текущем SDK каталог — `f4/blink`, `f4/blink-rtos`, `f4/unit-test-demo` и
`g0/blink`; совместимость со старым каталогом `bare-metal/` и `freertos/`
сохранена в резолвере и автодополнении.

### `stmtool build`

```bash
stmtool build [--release] [--clean] [--chip <чип>] [--verbose]
```

Собрать проект в текущей директории. Любая сборка выполняется внутри Docker-образа
SDK — пути через хостовый тулчейн больше нет. Артефакты кладутся в `out/`.

| Флаг | По умолчанию | Описание |
|------|--------------|----------|
| `--release` | выкл. | Сборка с `-O2 -DNDEBUG` |
| `--clean` | выкл. | Очистить директорию `out/` перед сборкой |
| `--chip` | из `stmproject.toml` | Переопределить целевой чип |
| `--verbose` / `-v` | выкл. | Показывать полный вывод CMake/Ninja |

Docker-образ — `ghcr.io/khosta77/stm32-sdk-build:latest`, переопределяется
переменной окружения `STMTOOL_DOCKER_IMAGE` (в CI она указывает на локально
собранный образ). Образ содержит запиненный ARM-тулчейн и заранее подготовленный
FreeRTOS-Kernel, поэтому сборка не требует сети.

### `stmtool config`

```bash
stmtool config [--chip <чип>]
```

Открыть интерактивный Kconfig-**menuconfig** TUI (curses) для проекта в
текущей директории и записать результат в `.config` — единственный источник
правды о содержимом прошивки начиная с SDK v0.2.2 (см.
[Конфигурацию](configuration.ru.md)). Зависимости между опциями
контролируются прямо в UI; проект без `.config` стартует с дефолтов дерева,
что делает эту команду путём миграции для старых проектов. Чип берётся из
`stmproject.toml`, если не переопределён через `--chip`.

### `stmtool test`

```bash
stmtool test [--verbose]
```

Собрать и запустить host-юнит-тесты SDK (`tests/host`) внутри Docker-образа,
используя его хостовый `g++`. Они проверяют переносимый слой — `driver::Result<T>`,
`DRV_TRY` и логику драйверов / сенсоров на переиспользуемых мок-шинах — без железа.
Код возврата ненулевой при любом провале.

### `stmtool flash`

```bash
stmtool flash [--tool <tool>] [--probe <serial>] [--verify] [--erase] [--project P] [--app A]
```

Прошить бинарник в подключённую плату.

| Флаг | По умолчанию | Описание |
|------|--------------|----------|
| `--tool` | `stlink` | Программатор (поддерживается backend `stlink`) |
| `--probe` | обязателен | Явный серийный номер физического ST-Link (передаётся в `st-flash --serial`) |
| `--verify` | выкл. | Прочитать и сверить после записи. `st-flash` (бэкенд `stlink`) всегда сверяет каждую запись, поэтому там это подразумевается. |
| `--erase` | выкл. | Полное стирание перед записью |

### `stmtool sdk update`

```bash
stmtool sdk update [--version <тег>]
```

Обновить кэш SDK в `~/.stmtool/stm32-sdk/`.

- Без `--version` — использует `[sdk] version` из `stmproject.toml` текущей
  директории, если он есть, иначе `develop`.
- С `--version 0.1.2` — забирает тег `v0.1.2`.
- С `--version develop` — pull последних изменений с `origin/develop`.

### `stmtool sdk list-versions`

```bash
stmtool sdk list-versions
```

Печатает все доступные теги SDK (сортировка по убыванию). Текущая
checked-out версия помечается `*` в конце строки.

### `stmtool sdk path`

```bash
stmtool sdk path
```

Печатает резолвнутый путь к корню SDK — удобно для отладки и скриптов.

### `stmtool doctor`

```bash
stmtool doctor
```

Проверяет наличие в `PATH`: Docker, `arm-none-eabi-gcc`, `cmake`, `st-flash`,
а также присутствует ли SDK-образ локально. Локальный `arm-none-eabi-gcc` ниже
GCC 14 отмечается как ошибка (сканирование модулей C++20 требует GCC >= 14).

### `stmtool completion`

```bash
stmtool completion <shell>
```

Печатает скрипт shell-completion для `bash`, `zsh` или `fish`. `install.sh`
устанавливает его автоматически.

### `stmtool show-version`

```bash
stmtool show-version
```

Печатает версию `stmtool`. Версия — `0.N`: minor авто-инкрементит CI на каждый
merge в `master` репозитория `stmtool` (`poetry-dynamic-versioning` читает тег
`v0.N`). Независима от релизного тега SDK.

## Порядок поиска SDK

Когда команде нужен корень SDK, `stmtool` проверяет в порядке:

1. Переменную окружения `STMSDK_PATH`.
2. Родительские директории исполняемого `stmtool`, содержащие `sdk/` и
   `templates/` (для checkout-сборок).
3. Кэш `~/.stmtool/stm32-sdk/` — создаётся первой командой через
   `git clone` репозитория.

Если кэш существует, `stmtool` вызывает `_checkout_version()` для нужной версии.

## Сборка, выбор приложения, QEMU и MCP

- `stmtool build [--project P] [--app A] [--config FILE] [--clean]` собирает
  один проект/приложение в изолированном дереве и публикует
  `out/.../firmware/` с `manifest.json`. Неоднозначный выбор приложения
  завершается ошибкой до Docker.
- `stmtool config [--project P] [--app A] [--config FILE] [--show]` правит
  сохранённый `.config` выбранного приложения или печатает слои и источники.
- `stmtool qemu [--project P] [--app A] [--model M] [--no-build]` собирает
  QEMU ELF, публикует `out/.../qemu/<model>/` и запускает профиль проекта
  (`qemu/<model>.toml`). Коды выхода: 0 успех, 1 провал теста, 2 таймаут,
  3 инфраструктурная ошибка/профиль.
- `stmtool flash [--project P] [--app A]` использует манифест прошивки (BIN,
  адрес, проверка SHA-256); legacy `out/*.bin` сохранён.
- `stmtool mcp serve [--root PATH] [--allow-write]` предоставляет list/describe/
  validate/doctor/build/flash-plan/flash по JSON-RPC stdio; по умолчанию
  read-only, прошивка требует `--allow-write` и `confirm=true`.
- Версия SDK закрепляется по коммиту и снимку per-SHA; `STMSDK_PATH` имеет
  приоритет и не изменяет локальный checkout.
