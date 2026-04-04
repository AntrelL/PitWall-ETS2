# SCS SDK — заметки

## Что это

SCS Software (разработчики ETS2 и ATS) предоставляют официальный SDK
для написания плагинов телеметрии. Это единственный официальный способ
читать данные из игры.

Репозиторий: https://github.com/SCSSoftware/scssdk

---

## Как работает

1. Создаём .dll с экспортируемой функцией `scs_telemetry_init`
2. Кладём .dll в `<ETS2>/bin/win_x64/plugins/`
3. При запуске игра сама загружает все .dll из этой папки
4. Игра вызывает `scs_telemetry_init` — мы регистрируем коллбэки
5. Игра вызывает наши коллбэки при изменении любого параметра

---

## Минимальная точка входа DLL

```cpp
#include "scssdk_telemetry.h"

SCSAPI_RESULT scs_telemetry_init(
    const scs_u32_t version,
    const scs_telemetry_init_params_t* const params)
{
    if (version != SCS_TELEMETRY_VERSION_1_00) {
        return SCS_RESULT_unsupported;
    }

    // params->register_for_channel — регистрация на изменение канала
    // params->register_for_event  — регистрация на событие

    return SCS_RESULT_ok;
}

SCSAPI_VOID scs_telemetry_shutdown(void) {
    // очистка
}
```

---

## Типы данных которые можно читать

### Каналы (меняются каждый кадр)

```
truck.speed                      — скорость м/с
truck.engine.rpm                 — обороты
truck.engine.gear                — текущая передача (0=нейтраль, <0=назад)
truck.fuel                       — топливо в литрах
truck.fuel.warning               — предупреждение о топливе
truck.engine.oil.pressure        — давление масла
truck.engine.oil.temperature     — температура масла
truck.engine.water.temperature   — температура охлаждающей жидкости
truck.wear.engine                — износ двигателя (0.0-1.0)
truck.wear.transmission
truck.wear.cabin
truck.wear.chassis
truck.wear.wheels
truck.navigation.speed.limit     — лимит скорости м/с
truck.navigation.distance        — расстояние до цели в метрах
truck.navigation.time            — время до цели в секундах
truck.odometer                   — одометр в км
truck.cruise_control.speed       — скорость круиз-контроля
truck.electric.enabled           — включено ли электричество
truck.engine.enabled             — включён ли двигатель
truck.brake.parking              — ручной тормоз
truck.brake.motor                — моторный тормоз
truck.lights.beam.low            — ближний свет
truck.lights.beam.high           — дальний свет
truck.lights.blinker.left.active
truck.lights.blinker.right.active
```

### События (происходят раз)

```
SCS_TELEMETRY_EVENT_started       — начало рейса
SCS_TELEMETRY_EVENT_paused        — пауза / выход из игры
SCS_TELEMETRY_EVENT_configuration — загрузка конфига (данные грузовика, работы)
SCS_TELEMETRY_EVENT_gameplay      — игровые события (штраф, доставка и т.д.)
```

---

## Данные о работе (через event configuration)

```
job.cargo.id          — ID груза
job.cargo.name        — название груза
job.cargo.mass        — масса в кг
job.source.city       — город отправления
job.destination.city  — город назначения
job.income            — доход (внутриигровая валюта)
job.delivery_time     — время доставки в секундах
```

---

## Важные ограничения

- DLL загружается в процесс ETS2 — крэш DLL = крэш игры
- Коллбэки вызываются из игрового потока — минимум работы в коллбэке
- Нельзя блокировать коллбэк — только записать данные и вернуться
- Shared memory — правильный паттерн для передачи данных наружу

---

## Нужные заголовки из SDK

```
scssdk.h                — базовые типы (scs_u32_t, scs_float_t и т.д.)
scssdk_value.h          — типы значений каналов
scssdk_telemetry.h      — scs_telemetry_init, регистрация коллбэков
scssdk_telemetry_truck_common_channels.h  — имена каналов грузовика
scssdk_telemetry_job_common_channels.h    — имена каналов работы
scssdk_telemetry_common_configs.h         — имена конфигурационных ключей
```

---

## Управление (будущее — Фаза 4)

SCS SDK официально поддерживает только чтение.
Для управления игрой варианты:
1. Консольные команды через именованный пайп (если игра поддерживает)
2. Исследование памяти процесса — запись значений напрямую
3. Симуляция ввода (SendInput) — ненадёжно

Это требует отдельного исследования при начале Фазы 4.
