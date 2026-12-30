<div align="center">

<img src="docs/images/logo.png" width="88" alt="">

# PitWall ETS2

**A pit wall for racing in Euro Truck Simulator 2**

The engineer sees the driver on a live map with timing, sectors and telemetry.<br>The driver hears the engineer on the radio.

<a href="https://github.com/AntrelL/PitWall-ETS2/releases/latest"><img src="https://img.shields.io/github/v/release/AntrelL/PitWall-ETS2?style=flat-square&color=5fb3ff&label=release" alt="Latest release"></a>
<img src="https://img.shields.io/badge/Windows-10%20%7C%2011-2b343e?style=flat-square" alt="Windows 10, 11">
<img src="https://img.shields.io/badge/Linux-Proton%20%7C%20Wine-2b343e?style=flat-square" alt="Linux, Proton, Wine">
<img src="https://img.shields.io/badge/ETS2-1.62.4.2-2b343e?style=flat-square" alt="ETS2 1.62.4.2">
<a href="LICENSE"><img src="https://img.shields.io/badge/licence-MIT-3ddc84?style=flat-square" alt="MIT"></a>

**English** · [Русский](README.ru.md)

[Download](https://github.com/AntrelL/PitWall-ETS2/releases/latest) · [Quick start](#quick-start) · [User guide](docs/USER-GUIDE.md) · [Roadmap](docs/ROADMAP.md)

</div>

![Race: map, timing, sectors and telemetry](docs/images/race-en.png)

> [!NOTE]
> Telemetry, the map, money and level and world commands have been tried in the real game 1.62.4.2 on Windows. Races, the radio and Linux only in the demo mode and by tests. [What is left to check](docs/ROADMAP.md#to-check-in-the-real-game-16242)

## Features

<table>
<tr>
<td width="50%" valign="top">
<a href="docs/images/telemetry-en.png"><img src="docs/images/telemetry-en.png" alt="Telemetry"></a>
<h4>Telemetry</h4>
Pedals, revs, G-force and the slip of every wheel on the second monitor, laps by sector.
</td>
<td width="50%" valign="top">
<a href="docs/images/replay-en.png"><img src="docs/images/replay-en.png" alt="Runs and replay"></a>
<h4>Runs and replay</h4>
An archive with replay. Two runs side by side over distance show where the time was lost. CSV export.
</td>
</tr>
<tr>
<td width="50%" valign="top">
<a href="docs/images/garage-en.png"><img src="docs/images/garage-en.png" alt="Garage"></a>
<h4>Garage</h4>
Finds the cars in your mods and edits engine, gearbox, chassis and physics. The setup is a separate mod, the car stays untouched.
</td>
<td width="50%" valign="top">
<a href="docs/images/map-en.png"><img src="docs/images/map-en.png" alt="Map"></a>
<h4>Map</h4>
Roads and cities from the files of the game, markers for pits and fuel, a ruler, and an arrow that leads the driver to any point.
</td>
</tr>
</table>

![Radio](docs/images/radio-en.png)

**Radio.** Push to talk through a calculated FM link: hiss, fading with distance from the pits, the real sound of the game behind the driver's voice. Frequencies and channels, a talk button on the keyboard or the wheel, start signals by ear.

![Two dashboards: modern and classic](docs/images/dashboard-en.png)

**Dashboards.** A phone or another window becomes the dashboard of the car: scan a QR code, nothing to install. Two looks, your own layouts, and the engineer can change what the driver sees.

**Timing.** Every simulated frame is timed and the front axle crosses the line, so the calculated time is within 0.01 ms at any frame rate. Start lights, false starts, a starting grid, circuits and rally stages from A to B.

**Races.** Several drivers on one map: one opens the race, the others join with an invitation. Common start by the lights, places and gaps, results for everybody. Teams with their own colours and boxes; rivals see only places and times.

**Two computers.** The engineer connects to the driver over IP, encrypted, Windows and Linux in any combination. Timing stays with the driver, so a lost connection does not spoil a run.

**And also.** Several windows for any monitors, messages over the game, time of day, weather and traffic, money and level, English and Russian, one-click updates, a demo mode that needs no game.

## How it works

![The plugin in the game sends every frame to PitWall on the driver's computer; it is connected to the engineer's PitWall](docs/images/how-en.svg)

One person can do both: everything also works on a single computer.

## Quick start

1. Download the file for your system from the [latest release](https://github.com/AntrelL/PitWall-ETS2/releases/latest). It is one file, nothing to install.

   | System | File | Needs |
   |---|---|---|
   | Windows 10, 11 | `PitWall-ETS2.exe` | Microsoft Edge |
   | Linux x86-64 | `PitWall-ETS2-linux` | Any usual browser, the game in Proton or Wine. First `chmod +x`. [More](docs/LINUX.md) |

2. Settings → set the game folder → "Install plugin".
3. Start the game and answer "OK" to the question about SDK features.
4. Tracks → "New" → "Record by driving", drive the track, then "Split into sectors" and "Save".
5. Race → choose the track → "Wait for start".

> [!TIP]
> To look around without the game: Settings → "Turn demo on". Windows may warn about an unknown publisher, because the file is not signed.

## Documentation

| Using it | How it is made | What is next |
|---|---|---|
| [User guide](docs/USER-GUIDE.md) | [Architecture](docs/ARCHITECTURE.md) | [Roadmap](docs/ROADMAP.md) |
| [Two computers](docs/REMOTE.md) | [API](docs/API.md) | [Detailed plans](docs/PLANS.md) |
| [Linux](docs/LINUX.md) | [Data formats](docs/DATA-FORMATS.md) | [First session with the game](docs/GAME-CHECK.md) |
| [Radio](docs/RADIO.md) | [Plugin and SDK](docs/SCS-SDK.md) | [Steam](docs/STEAM.md) |
| [Garage](docs/GARAGE.md) | [Development](docs/DEVELOPMENT.md) | [Live tuning](docs/LIVE-TUNING.md) |
| [Race rules](docs/RACE-RULES.md) | [Decisions](docs/DECISIONS.md) | [Changelog](CHANGELOG.md) |
| [Updates](docs/UPDATES.md) | | |

## Building

Windows 10 or 11 x64 and Python 3. The compiler is downloaded into the project folder on the first build.

```
build.bat
```

The Linux file is built on Windows too: [Development](docs/DEVELOPMENT.md#building).

## Licence

[MIT](LICENSE). Third-party parts and their licences are listed in [thirdparty](thirdparty/README.md).
PitWall is not affiliated with SCS Software. Euro Truck Simulator 2 is a trademark of SCS Software.
