# Архитектура PitWall ETS2

## Обзор компонентов

```
┌──────────────────────────────────────────────────────────────┐
│                    PitWall-ETS2.exe                           │
│                                                               │
│  ┌─────────────────────────────────────────────────────────┐ │
│  │  WebView2 (Chromium/Edge, встроен в Windows 10/11)      │ │
│  │                                                         │ │
│  │   Launcher UI  │  Settings  │  Extract  │  Dashboard    │ │
│  │   (HTML/CSS/JS — встроен inline в exe)                  │ │
│  └──────────────────────────┬──────────────────────────────┘ │
│                             │ PostWebMessageAsJson /          │
│                             │ postMessage(JSON.stringify)     │
│  ┌──────────────────────────▼──────────────────────────────┐ │
│  │                   C++ Core                               │ │
│  │  Config │ ETS2 Detect │ Dialogs │ Extract │ Data Bridge  │ │
│  └──────────────────────────┬──────────────────────────────┘ │
│                             │ shared memory                   │
└─────────────────────────────│────────────────────────────────┘
                              │ Local\PitWallETS2Data
┌─────────────────────────────│────────────────────────────────┐
│   Euro Truck Simulator 2.exe                                  │
│                                                               │
│          ┌──────────────────▼─────────────────┐              │
│          │         ets2-pitwall.dll            │              │
│          │  SCS SDK plugin — встроен в exe,    │              │
│          │  извлекается через Extract меню     │              │
│          └────────────────────────────────────┘              │
└──────────────────────────────────────────────────────────────┘
```

---

## Компоненты

### 1. PitWall-ETS2.exe

Единственный файл для пользователя. Содержит:

- **WebView2 UI** — весь интерфейс (HTML/CSS/JS) встроен как inline-строка
- **C++ Core** — логика настроек, детектирования ETS2, диалогов, извлечения ресурсов
- **Data Bridge** — (Фаза 2) читает shared memory и передаёт данные в WebView2
- **Embedded resources** — `ets2-pitwall.dll` встроена как байтовый массив

Зависимости: только системные DLL Windows (`user32`, `kernel32`, `ole32` и т.д.)
и WebView2 Runtime (входит в Edge, есть на любой Windows 10/11 с обновлениями).

### 2. ets2-pitwall.dll

Встроена внутрь exe. Пользователь получает её через Extract меню.

Устанавливается в:
```
<ETS2>\bin\win_x64\plugins\ets2-pitwall.dll
```

ETS2 загружает все DLL из папки `plugins\` при старте и вызывает:
- `scs_telemetry_init` — инициализация
- `scs_telemetry_shutdown` — выгрузка

В Фазе 2 DLL будет писать телеметрию в shared memory.
В Фазе 4 — читать команды из shared memory и применять их в игре.

### 3. Shared Memory (Фаза 2+)

Имя: `Local\PitWallETS2Data`

```
DLL (пишет каждый кадр) ──► shared memory ──► exe (читает ~60fps)
                                                      │
                                                      ▼
                                               PostWebMessageAsJson
                                                      │
                                                      ▼
                                               JS Dashboard (рендер)
```

В Фазе 4 — двусторонний канал: exe пишет команды, DLL их исполняет.

---

## C++ ↔ WebView2 протокол

### JS → C++ (`window.chrome.webview.postMessage`)

```js
postMessage(JSON.stringify({ type: 'browseFolder' }))
postMessage(JSON.stringify({ type: 'detectETS2' }))
postMessage(JSON.stringify({ type: 'validatePath', path: '...' }))
postMessage(JSON.stringify({ type: 'saveSettings', ets2Path: '...' }))
postMessage(JSON.stringify({ type: 'extractResource', id: 'plugin_dll' }))
```

### C++ → JS (`PostWebMessageAsJson`)

```json
{ "type": "init",           "firstLaunch": true, "config": { "ets2Path": "..." } }
{ "type": "folderSelected", "path": "..." }
{ "type": "detected",       "path": "..." }
{ "type": "pathValidated",  "valid": true }
{ "type": "settingsSaved" }
{ "type": "extractDone",    "name": "ets2-pitwall.dll" }
```

**Важно:** использовать `PostWebMessageAsJson` (не `PostWebMessageAsString`).
`AsString` доставляет сырую строку — `e.data` будет `string`, а не объект.
`AsJson` парсит JSON автоматически — `e.data` уже объект.

---

## Структура файлов

```
PitWall-ETS2/
├── src/
│   ├── main.cpp              — Win32 + WebView2 + весь UI inline
│   └── plugin/
│       └── plugin.cpp        — SCS SDK плагин (stub → полная реализация в Фазе 2)
├── cmake/
│   └── embed_binary.cmake    — конвертирует бинарник в C++ массив байт
├── scripts/
│   └── download_webview2.bat — скачивает WebView2 SDK с NuGet
├── thirdparty/
│   └── webview2/             — WebView2 SDK (headers + WebView2LoaderStatic.lib)
├── docs/
├── build/                    — артефакты сборки (не в git)
│   ├── Release/
│   │   └── PitWall-ETS2.exe
│   └── plugin_data.cpp       — авто-генерируется из ets2-pitwall.dll
├── CMakeLists.txt
└── build.bat
```

---

## Система встраивания ресурсов

```
cmake --build → ets2-pitwall.dll
                      │
                      ▼ embed_binary.cmake
              plugin_data.cpp:
                extern const uint8_t  PLUGIN_DLL[]    = { 0x4D, 0x5A, ... };
                extern const uint32_t PLUGIN_DLL_SIZE = 12345U;
                      │
                      ▼ компилируется в PitWall-ETS2.exe
              ExtractPluginDll() → GetSaveFileNameW → WriteFile
```

Добавление нового ресурса: добавить `add_custom_command` в CMakeLists.txt,
добавить элемент в Extract-модалку, добавить обработчик в `OnWebMessage`.

---

## Структура TelemetryData (Фаза 2)

```cpp
struct TruckData {
    float speed;              // м/с
    float rpm;
    int   gear;               // <0 = задний ход, 0 = нейтраль
    float fuel;               // литры
    float fuelCapacity;
    float engineTemperature;
    float oilTemperature;
    float oilPressure;
    float wearEngine;         // 0.0–1.0
    float wearTransmission;
    float wearCabin;
    float wearChassis;
    float wearWheels;
    bool  engineEnabled;
    bool  parkBrake;
    bool  blinkerLeft;
    bool  blinkerRight;
    bool  lightsBeam;
};

struct NavigationData {
    float  distanceToDestination;
    float  timeToDestination;
    float  speedLimit;
    float  heading;
    double posX, posY, posZ;
};

struct JobData {
    char  sourceCity[64];
    char  destinationCity[64];
    char  cargoName[64];
    float cargoMass;
    float income;
    float remainingTime;
    bool  isActive;
};

struct TelemetryData {
    uint32_t       version;      // версионирование структуры
    bool           gameRunning;
    bool           gamePaused;
    TruckData      truck;
    NavigationData navigation;
    JobData        job;
};
```

Все строки — `char[N]`, никаких указателей. `version` позволяет
exe и DLL разных версий работать без краша.

---

## Сборка

```
build.bat
  ├── vcvarsall x64          — инициализация MSVC окружения
  ├── download_webview2.bat  — WebView2 SDK с NuGet (один раз)
  ├── cmake -S . -B build    — конфигурация
  └── cmake --build build --config Release
        ├── ets2-pitwall.dll      — plugin
        ├── plugin_data.cpp       — embed_binary.cmake генерирует
        └── PitWall-ETS2.exe      — финальный артефакт
```
