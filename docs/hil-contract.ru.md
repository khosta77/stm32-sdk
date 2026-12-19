# Контракт стенда HIL и событий RTT (v1)

Стенд HIL запускает тестовые прошивки на реальных платах. Всё, что
проверяется без платы — валидация профилей, разбор RTT и отчёты — входит в
хостовые тесты. Офлайн-интеграционные тесты OpenOCD используют управляемый
процесс и TCP-сервер; фактическая совместимость с пробником и SWD отмечается
для HIL-прогона на плате.

## Профиль стенда

Профили лежат в `tests/hil/profiles/<имя>.toml`. Профиль фиксирует точный МК,
серийный номер SWD-программатора, подключение UART, требования к оснастке и
таймауты. Профили G0 и F407 независимы; ошибка одного не блокирует другой.

```toml
[profile]
name = "f4-discovery"
board = "f4-discovery"
revision = "rev-C"
target = "STM32F407VG"
probe = "stlink"
interface_cfg = "interface/stlink.cfg"
transport = "hla_swd"
target_cfg = "target/stm32f4x.cfg"
probe_serial = "066EFF495750724967204239"
swd_speed_khz = 4000
rtt_address = 0x20000000
rtt_size = 0x20000
rtt_channel = 0

[uarts.console]
device = "/dev/cu.usbmodemF4"
baud = 115200
role = "console"

[uarts.loopback]
device = "/loopback/USART2"
baud = 115200
role = "loopback"
fixture = "PA2-PA3 jumper"

[uart_test]
mode = "loopback"
role = "loopback"

[checks]
required = ["hsi16", "hse-pll168", "uart-echo"]

[timeouts]
flash_s = 30
rtt_capture_s = 10
test_s = 60

[fixture]
required = ["SWD", "USART2 loopback jumper"]
notes = "PA2 TX wired to PA3 RX"
```

Поля:

- `profile.target` — точный МК; `board` и `revision` идентифицируют плату.
  `probe_serial` выбирает программатор при нескольких подключённых.
  `probe`, `interface_cfg`, `transport`, `target_cfg` и `swd_speed_khz` явно
  задают backend адаптера OpenOCD, транспорт SWD, target-скрипт и скорость
  (F407: `target/stm32f4x.cfg`; G0: `target/stm32g0x.cfg`). Сама проверка
  наличия пробника выполняется запуском OpenOCD; `adapter list` перечисляет
  только встроенные драйверы и не используется как список пробников.
- `uarts.<роль>` фиксирует устройство, baud и оснастку; роли: `console`
  (USART1 на G0 через FT232RL J301) и `loopback`. Отсутствие нужной роли —
  инфраструктурная ошибка, а не провал теста.
- `uart_test.mode` — `loopback` для перемычки PA2-PA3 на F407 или
  `host-echo` для USART1 G0 через настроенный FT232RL J301 console.
  `uart_test.role` должен существовать в `[uarts]`; корректный, искажённый
  кадр и отсутствие ответа проверяются через офлайн-транспорт.
- `checks.required` перечисляет обязательные check ID профиля. Поток без
  любого обязательного события — ошибка даже при `END PASS`.
- `timeouts` в секундах: прошивка, захват RTT, общий таймаут теста.
- `fixture.required` — физические требования, проверяемые оператором.

## Выбор прошивки

Runner получает явный `--firmware <elf>` с SHA-256 или комплект через
манифест аппаратной прошивки
(`out/<project>/<app>/firmware/manifest.json`, см. `BLD-01`). Манифест
указывает чип и плату; несовпадение с профилем отвергается до прошивки.
QEMU ELF не принимается. Артефакты прогона пишутся отдельно от прошивки:

```text
hil-artifacts/<run-id>/
  flash.log        # stdout/stderr OpenOCD при прошивке/проверке
  openocd.log      # отдельный служебный лог RTT-сессии OpenOCD (TCP — только RTT)
  rtt.log          # сырые байты RTT, принятые по TCP-каналу
  firmware.log     # расшифрованные строки прошивки
  result.json      # структурированный итог
  junit.xml        # отчёт CI
```

## Протокол событий RTT

Каждое событие — строка ASCII, завершённая `\n` (завершающий `\r`
игнорируется). Поля разделены одним пробелом; сообщение может содержать
любые печатные символы кроме перевода строки.

```text
RTT/1 BUILD <build-id> TEST <test-id> SEQ <n> START
RTT/1 BUILD <build-id> TEST <test-id> SEQ <n> INFO <message>
RTT/1 BUILD <build-id> TEST <test-id> SEQ <n> RESULT <PASS|FAIL|ERROR|SKIP> <check-id>
RTT/1 BUILD <build-id> TEST <test-id> SEQ <n> END <PASS|FAIL|ERROR>
```

Правила:

- `BUILD` идентифицирует сборку прошивки. Ожидаемый build ID обязателен:
  `hil_build_id` манифеста должен быть встроен в ELF, а чужой или старый
  build ID делает прогон инфраструктурной ошибкой.
- `TEST` идентифицирует тест и не меняется в пределах прогона. Смена test ID
  в одном потоке — конфликт ID.
- `SEQ` монотонно растёт для пары build/test; дубли или перестановки
  фиксируются.
- `START` открывает тест, `RESULT` пишет проверку, `END` — обязательное
  терминальное событие. `PASS` требует хотя бы одного `RESULT PASS` и
  отсутствия проваленных проверок; пустой лог или поток без `END` никогда не
  считается успехом.
- Частичные строки буферизуются до `\n`; байты, не начинающиеся с `RTT/1 `,
  попадают в `firmware.log`.

### Примеры

Успех:

```text
RTT/1 BUILD a1b2c3d4 TEST clock-hsi SEQ 1 START
RTT/1 BUILD a1b2c3d4 TEST clock-hsi SEQ 2 RESULT PASS clock-hsi-16mhz
RTT/1 BUILD a1b2c3d4 TEST clock-hsi SEQ 3 END PASS
```

Провал теста (`END FAIL`):

```text
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 1 START
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 2 RESULT FAIL uart-mismatch
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 3 END FAIL
```

Таймаут / нет терминального события:

```text
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 1 START
RTT/1 BUILD a1b2c3d4 TEST uart-loop SEQ 2 INFO waiting for loopback
```

Без `END` до `test_s` — таймаут. Ошибка адаптера/программатора до событий
теста — инфраструктурная ошибка (`status: "infra_error"`), отличная от
`status: "fail"` и `status: "timeout"`.
