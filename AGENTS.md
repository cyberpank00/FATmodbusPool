# FAT Modbus Pool

Статическое Windows-приложение (Qt6 Widgets + libmodbus) — сервисный Modbus
RTU/TCP поллер (master/client). Однооконный минималистичный интерфейс по мотивам
Rilheva Modbus Pool.

## Окружение (проверено)
- Статический Qt 6.11.1 (MinGW): `D:\qt-static\install-size`
- Компилятор: MinGW GCC 13.1.0 — `C:\Qt\Tools\mingw1310_64`
- Генератор: Ninja — `C:\Qt\Tools\Ninja`
- libmodbus: вендорится в `third_party/libmodbus` (тег v3.1.12, собирается статически
  из исходников, конфиг — `third_party/libmodbus-config/config.h`)

## Локальные патчи libmodbus (обязательны для Windows!)
Upstream v3.1.12 сломан на Windows: проверки `fd >= FD_SETSIZE` некорректны для
Winsock (fd_set — счётный массив хендлов, значение хендла не связано с FD_SETSIZE).
Патчи в рабочей копии `third_party/libmodbus` (не сбрасывать `git checkout`!):
- `src/modbus.c` `_modbus_receive_msg`: guard `ctx->s < 0 || ctx->s >= FD_SETSIZE`
  отключён на win32 (RTU-бэкенд там вообще не использует ctx->s).
- `src/modbus-tcp.c`: все проверки `>= FD_SETSIZE` (в `_connect`, после `socket()`,
  `accept()`, в flush/select) обёрнуты в `#ifndef OS_WIN32`.
Плюс обход в `src/modbus/ModbusClient.cpp`: после RTU-подключения вызывается
`modbus_set_socket(ctx, 1)` (на win32 RTU ctx->s остаётся -1).

## Диагностика
`tools/rtu_test.c` → `build\rtu_test.exe`:
- `rtu_test COM3 probe <baud> <slave> <stop> <addr>` — одиночное чтение RTU
- `rtu_test COM3 scan` — перебор baud/parity/slave
- `rtu_test COM3 coils <baud> <slave>` — проверка чтения coil с кадрами
- `rtu_test <ip> tcp <port> <slave> <addr>` — TCP: FC03 и FC04 с кадрами

## Сборка (PowerShell)
```powershell
$env:PATH = "C:\Qt\Tools\mingw1310_64\bin;C:\Qt\Tools\Ninja;" + $env:PATH
& D:\qt-static\install-size\bin\qt-cmake.bat -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```
Результат: `build\bin\FATmodbusPool.exe` — полностью статический (зависит только от
системных Windows DLL, без Qt DLL / libgcc / libstdc++ / pthread).
Release линкуется с `-s` (strip, ~19 МБ) и автоматически сжимается UPX post-build
шагом до ~7 МБ (учтите возможные ложные срабатывания антивирусов на UPX-упаковку).

## Структура
- `src/MainWindow.*` — окно: тулбар, панель настроек (TCP/Serial), Connect/Add register,
  строка статуса, таблица регистров.
- `src/model/` — `RegisterEntry` + `RegisterTableModel` (колонки: Address, Alias,
  Current value, ReadOnly, Function, Type, Multiplier, Offset, Decimal places).
- `src/modbus/ModbusClient.*` — обёртка над libmodbus (RTU + TCP).
- `src/modbus/PollingWorker.*` — цикл опроса в отдельном потоке; форматирование значений
  (raw * Multiplier + Offset, тип, порядок слов).
- `src/config/ConfigSerializer.*` — сохранение/загрузка конфигурации в XML.
- `src/ui/` — `AddRegisterDialog` (порядок слов закодирован в типе),
  `ComboBoxDelegate` (выпадающие списки в таблице), `CheckBoxDelegate` (ReadOnly).
