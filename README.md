# PitWall ETS2

**English** · [Русский](README.ru.md)

[![Latest release](https://img.shields.io/github/v/release/AntrelL/PitWall-ETS2?color=5fb3ff)](https://github.com/AntrelL/PitWall-ETS2/releases/latest)
[![MIT licence](https://img.shields.io/badge/licence-MIT-3ddc84)](LICENSE)

A pit wall for racing in Euro Truck Simulator 2. The engineer sees the driver on a live map with timing, sectors and
telemetry; the driver gets start lights, gaps and messages over the game.

![Race: map, timing, sectors and telemetry](docs/images/race-en.png)

One file, nothing to install. Windows 10/11 with Microsoft Edge, or Linux with the game in Proton and any usual browser. The target game version is **1.50.4.1**.

> PitWall has not been tried in the real game yet, only in its demo mode and by automated tests.
> The [roadmap](docs/ROADMAP.md) lists what is left to check.

## Features

- **Race.** Live map, start lights, guidance to the start box, false starts, sectors and the gap to a reference run.
  Every simulated frame is timed, so lap times do not depend on the refresh rate.
- **Tracks.** Record a route by driving it or draw it on the map. Circuits and rally stages from A to B.
- **Runs.** An archive with replay, charts, comparison of two runs and CSV export.
- **Telemetry.** A board for the second monitor: pedals, revs, G-force, slip of every wheel, laps by sector.
- **Garage.** Finds the cars in your mods and edits their engine, gearbox, chassis and physics. A setup is a separate mod,
  the car mod stays untouched, and telemetry confirms what is really fitted.
- **Two computers.** The engineer connects to the driver over IP, encrypted. Timing stays with the driver, so a lost
  connection does not spoil a run.
- **Radio.** Push to talk with the sound of a real set, frequencies, a talk button on the wheel, voice prompts instead of a HUD.
- **Map.** Cities of the game, driven roads, markers, a ruler and an arrow that leads the driver to any point.
- **Engineer.** Messages over the game, time of day, weather and traffic.
- English and Russian, several windows, one-click updates, and a demo mode that needs no game.

| Garage | Replay and comparison |
|---|---|
| ![Garage](docs/images/garage-en.png) | ![Replay](docs/images/replay-en.png) |

## Quick start

1. Download `PitWall-ETS2.exe` from the [latest release](https://github.com/AntrelL/PitWall-ETS2/releases/latest) and run it.
   To look around without the game: Settings → "Turn demo on".
2. Settings → set the game folder → "Install plugin".
3. Start the game and answer "OK" to the question about SDK features.
4. Tracks → "New" → "Record by driving", drive the track, then "Split into sectors" and "Save".
5. Race → choose the track → "Wait for start".

Windows may warn about an unknown publisher: the file is not signed.

On Linux download `PitWall-ETS2-linux` and start it from a terminal or a launcher. The window opens in your browser. [More about Linux](docs/LINUX.md)

```
chmod +x PitWall-ETS2-linux
./PitWall-ETS2-linux
```

## Building

You need Windows 10/11 x64 and Python 3. The compiler is downloaded into the project folder on the first build.

```
build.bat
```

## Documentation

| File | About |
|---|---|
| [LINUX.md](docs/LINUX.md) | Linux: what differs, how it works with Proton |
| [User guide](docs/USER-GUIDE.md) | Every section of the program |
| [Two computers](docs/REMOTE.md) | Driver and engineer over the network |
| [Radio](docs/RADIO.md) | Push to talk, frequencies, sound |
| [Garage](docs/GARAGE.md) | Car mods and setups |
| [Race rules](docs/RACE-RULES.md) | Exact rules of the start, timing and validity |
| [Architecture](docs/ARCHITECTURE.md) | How the program is built |
| [API](docs/API.md) | Requests and events between the interface and the core |
| [Data formats](docs/DATA-FORMATS.md) | Files on disk and shared memory |
| [Plugin and SDK](docs/SCS-SDK.md) | What the game reports and how |
| [Development](docs/DEVELOPMENT.md) | Building, checks, code rules |
| [Updates](docs/UPDATES.md) | How updates work, how to release |
| [Decisions](docs/DECISIONS.md) | Why it is done this way |
| [Roadmap](docs/ROADMAP.md) | What is next, with [detailed plans](docs/PLANS.md), [Steam](docs/STEAM.md), [live tuning](docs/LIVE-TUNING.md) |
| [Changelog](CHANGELOG.md) | History of versions |

## Licence

[MIT](LICENSE). Third-party parts and their licences are listed in [thirdparty](thirdparty/README.md).
PitWall is not affiliated with SCS Software. Euro Truck Simulator 2 is a trademark of SCS Software.
