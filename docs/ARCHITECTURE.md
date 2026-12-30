# Architecture

```
eurotrucks2.exe                         PitWall-ETS2.exe
┌──────────────────┐ shared memory  ┌─────────────────────────────────────────────┐
│ ets2-pitwall.dll │ ─────────────► │ ShmSource ─► App ─► RaceEngine ─► Store     │
│ (src/plugin)     │                │              │  └─► RoadMap                 │
└──────────────────┘                │              ├─► Hud (window over the game) │
        ▲ keyboard: game console    │              │ JSON                         │
        └────────────────────────── │              ├─► WebView2: src/ui           │
                                    │              └─► Link ─► engineer's PitWall │
                                    └─────────────────────────────────────────────┘
```

| Folder | Responsibility | Depends on |
|---|---|---|
| `src/shared` | Format of the shared memory | — |
| `src/plugin` | DLL inside the game: copies SDK channels to the shared memory | shared, SCS SDK |
| `src/core` | Tracks, timing, storage, save editing, mod archives and car setups, demo driver | shared, nlohmann/json |
| `src/app` | Windows, WebView2, HUD, the installed game, network link, API for the interface | core, Monocypher |
| `src/linux` | The same for Linux: browser instead of WebView2, X11, Proton | app, core |
| `src/tools` | `car`: car setups from the command line | core |
| `src/ui` | Interface: HTML, CSS, JS without a bundler or libraries | API |
| `tests` | Tests of the core, the plugin and the network channel | core, plugin, app |

`src/core` knows nothing about windows and the interface. All race logic lives there and is covered by tests.

The drawing shows Windows. On Linux `src/linux` replaces the files of `src/app` that have the same name: the interface runs in the user's browser over
a WebSocket, telemetry comes through a file. See [LINUX.md](LINUX.md).

## Data flow

1. On every frame the plugin writes a snapshot of the state and adds a motion sample to the ring buffer.
2. `App::tick` takes all new samples every 15 ms. The buffer holds over a minute, so no frame is lost even when the window is busy.
3. Every sample goes through `RaceEngine::feed`. The moment of crossing a line is calculated between two frames.
4. 20 times a second `App::pushLive` sends the event `live` to the interface and the HUD is redrawn.
5. A finished run goes to `Store`, the reference and the best sectors are recalculated.

The program has one thread. Exceptions: typing into the game console (`game::sendConsole`), updates, and the sound of the radio, which the browser
engine runs in its audio thread (`RADIO_WORKLET` in `radio.js`).
`Updater` works in its own thread and only offers its state, which `App::tick` picks up.

There may be several windows (`Window` in `main.cpp`). Each has its own WebView2 with the whole interface, the core is one.
After a request that changes data `App::sync` sends the event `sync` to the other windows.

## Two computers

`Link` carries the requests of the engineer's windows to the driver's `App` and the events back. The engineer's `App` does not read
the game and does not take time. Details: [REMOTE.md](REMOTE.md).

## Radio

Voice is recorded and played by the interface, only in the main window. The core passes the messages on (`radio.send`, event `radio`) and reads the talk
button (`src/app/input.cpp`) and the sound of the game (`src/app/game_sound.cpp`). Details: [RADIO.md](RADIO.md).

## Time

`paused_simulation_time` of the SDK is used, the time of the game physics. It stands during a pause and does not depend on FPS.
Lines are crossed by the front axle; the moment is calculated between two frames: [RACE-RULES.md](RACE-RULES.md#lines).
If the game restarts the clock (a save is loaded), the plugin increases `epoch` and the current run is aborted.

## Coordinates

As in the game: x is east, y is up, z is south, metres. Heading is a fraction of a turn counter-clockwise, 0 is north, 0.25 is west.
Conversions are in `src/core/geometry.h`, their copy for the interface is in `src/ui/base.js`.

## One file

The interface, the plugin and `WebView2Loader.dll` are resources of the exe (`src/app/resources.rc`).
The loader is unpacked to the data folder, the plugin goes to the game folder when the user presses the button.

## Demo mode

`DemoDriver` gives the same motion samples as the plugin. The rest of the code cannot tell it from the game.
Demo data is in its own subfolder `demo`.

## Languages

The program starts in English, Russian is chosen in the settings. Texts in the code are Russian for historical reasons.
`L()` in `i18n.js` translates them when they are shown: inside `h()`, `fill()`, `setText()` and on canvases, so messages of the core
are translated too. HUD texts are in `src/app/lang.cpp`. `scripts/check_lang.py` finds texts without a translation.

## Interface

| File | Contents |
|---|---|
| `base.js` | DOM, requests, formatting, geometry, the common state `S` |
| `i18n.js` | Dictionary and the function `L()` |
| `map.js` | Map: layers, zoom, smooth lines, tracks and the car |
| `cities.js` | Built-in list of cities for a computer without the game |
| `widgets.js` | Common parts: clock, sectors, revs, G-force, charts |
| `race.js`, `atlas.js`, `board.js`, `garage.js`, `tracks.js`, `runs.js`, `pages.js` | Sections |
| `room.js` | Teams, race of several drivers, the table of places; common start and results; `src/app/race.cpp`, `event.cpp` and `room.cpp` on the other side |
| `pit.js` | Pit stop of the engineer; its steps on the driver's computer are in `src/app/pit.cpp`, the calculation in `src/core/pit_stop.cpp` |
| `panel.js` | Draws panels, their instruments and the rev counter; also sent to phones, so it uses nothing from the other files |
| `panels.js` | Editor of panels and the window with one panel (page `panel:<id>`) |
| `screens.js`, `phone.html` | Phones: QR code and list of devices in the settings; the page a phone opens. Served by `src/app/screens.cpp`: HTTP on port 47801, values as server-sent events, read-only |
| `radio.js` | Radio: microphone, FM link, start signals, its page |
| `selftest.js` | End-to-end check |
| `main.js` | Menu, events, start |

A section is a function that returns `{el, live, refresh, destroy}` and optionally `trackChanged`, `log`, `map`.
Layouts are checked at 1880×990 and 1264×930: monitors of 1920×1080 and 1280×1024 without window frames.
