# Контракт стенда HIL и событий RTT (v1)

Стенд HIL запускает тестовые прошивки на реальных платах. Всё, что
проверяется без платы — валидация профилей, разбор RTT и отчёты — входит в
хостовые тесты.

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
probe_serial = "066EFF495750724967204239"
swd_speed_khz = 4000

[uarts.console]
device = "/dev/cu.usbmodemF4"
baud = 115200
role = "console"

[uarts.loopback]
device = "/loopback/USART2"
baud = 115200
role = "loopback"
fixture = "PA2-PA3 jumper"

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
- `uarts.<роль>` фиксирует устройство, baud и оснастку; роли: `console`
  (USART1 на G0 через FT232RL) и `loopback`. Отсутствие нужной роли —
  инфраструктурная ошибка, а не провал теста.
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
  flash.log        # stdout/stderr адаптера
  rtt.log          # сырые байты RTT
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

- `BUILD` идентифицирует сборку прошивки (префикс или полный SHA-256
  манифеста). Runner ожидает один build ID на прогон; чужой или старый build
  ID делает прогон инфраструктурной ошибкой.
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
