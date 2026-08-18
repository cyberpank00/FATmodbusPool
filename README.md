# FAT Modbus Pool

![FAT Modbus Pool](DOC/img/title_img.png)

Простая утилита для сервисного опроса устройств по **Modbus RTU** и **Modbus TCP**.
Однооконный минималистичный интерфейс, полностью статическая сборка — один exe-файл
без зависимостей.

## Возможности

- Опрос устройств по Modbus RTU (COM-порт) и Modbus TCP
- Функции чтения: Coils (01), Discrete Inputs (02), Holding Registers (03), Input Registers (04)
- Типы данных: биты, 16/32/64-битные целые (signed/unsigned), float, double —
  с выбором порядка слов (word swap / word reverse)
- Пересчёт значений: множитель, смещение, число знаков после запятой
- Запись значений прямо в таблице (coils и holding-регистры) при снятой галочке ReadOnly
- Автоматическое обнаружение COM-портов (с обновлением на лету)
- Раздельная индикация: порт открыт / устройство отвечает
- Сохранение и загрузка конфигурации опроса в XML

## Сборка

Требуется: статический Qt 6 (MinGW), CMake, Ninja. Подробности — в [AGENTS.md](AGENTS.md).

```powershell
qt-cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

Результат: `build/bin/FATmodbusPool.exe` — статический бинарник (~7 МБ, сжат UPX).

В комплекте консольная утилита диагностики связи `tools/rtu_test.c` (`build/rtu_test.exe`).

## Стек

- Qt 6 (Widgets, статическая линковка)
- [libmodbus](https://github.com/stephane/libmodbus) v3.1.12 (вендорится в `third_party/`,
  с патчами для корректной работы на Windows)

---

Build by **Fatec Avtomation Co**
