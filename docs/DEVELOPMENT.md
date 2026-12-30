# Development

## Building

You need Windows 10/11 x64 and Python 3. The rest is downloaded to `.tools` on the first build (about 200 MB), nothing is installed in the system.

```
build.bat              build and run the tests
build.bat -NoTests     only build
build.bat -Clean       from scratch
```

For Linux run `scripts\build-linux.ps1` afterwards: `build\linux\PitWall-ETS2-linux`, `car`, `core-tests`, `link-tests`.

The compiler is llvm-mingw (clang), for Linux Zig; the build is CMake and Ninja. Versions are fixed in `scripts/bootstrap.ps1`.

## Checks

| What | How | What it checks |
|---|---|---|
| `core-tests` | `build.bat` | Timing, start, storage, saves, archives, setups |
| `link-tests` | `build.bat` | Encrypted channel: keys, rubbish, large messages, a lost connection |
| `sound-tests` | `build.bat` | Captures the sound of one process. The test tone is at -66 dB, not to be heard; skipped without a sound device |
| `plugin-tests` | `build.bat` | Loads the DLL like the game and compares the shared memory |
| Translations | `python scripts\check_lang.py` | Whether every text exists in English |
| Real map | `PitWall-ETS2.exe --selftest world --data <dir>` | Needs the game: `gamePath` in `<dir>/config.json`. Screenshots in `<dir>/shots` |
| End to end | `scripts\selftest.ps1` | Starts the program with demo data and walks through every screen, 1 to 1.5 minutes |
| Update | `scripts\test-update.ps1` | A copy named 0.0.1 updates itself from GitHub |

Screenshots of the end-to-end check are in `build\selftest\<part>\shots`. Look at them after changing the interface.
`scripts\make-images.ps1` takes the screenshots of the README in both languages.
The parts are independent and run side by side: `race`, `editor`, `archive`, `pit`, `map`, `garage`, `grid`, `link`, `radio`, `library`, `english`,
`screens-wide`, `screens-square`. The part `map` takes both monitors for a couple of seconds to check the layout of windows.
`link`, `radio` and `library` talk to two more copies of the program that play the driver.

The self-test uses a generated microphone and `--mute-audio`. **`--mute-audio` does not silence the voice of the system**, so checks must never turn on
the computer voice. `core-tests` and `link-tests` for Linux run in WSL: `wsl ./build/linux/core-tests`.

## Command line

`--demo` demo mode, `--data <folder>` another data folder, `--size <w> <h>` size of the window contents,
`--connect "<invitation>"` connect to a driver, `--selftest <part>` automated check, `--wait <pid>` used by the updater.

## Terms

Use the same word for the same thing in the interface, messages and documents.

| Meaning | English | Russian |
|---|---|---|
| Driven wheel turns faster than the car moves | Wheelspin | Пробуксовка |
| Braked wheel turns slower or stands | Lock-up | Блокировка |
| Angle between the nose of the car and its movement | Slide | Скольжение |
| None of the three | No slip | Без скольжения |
| Pedal and its position | Clutch | Сцепление. Never for tyre grip |
| The person in the car | Driver | Пилот, not гонщик |
| One timed drive | Run | Заезд |
| Aborted run | DNF | Сход |
| Part of a lap between two lines | Sector | Сектор, plural секторы |
| Intermediate line of a rally stage | Split | Отсечка |
| Run used for comparison | Reference | Эталон |
| Marked spot for a standing start | Grid slot | Место на решётке |
| Silence of the radio without a signal | Squelch | Шумоподавление |
| Process under way | Updating… | A noun: Обновление…, never Обновляю… |
| Gear on the output of the gearbox | Final drive | Главная передача |
| Share of braking on the front axle | Front brake bias | Баланс тормозов вперёд |

## Rules

- Race logic belongs to `src/core`, without the Windows API, with a test for every rule.
- New code has to work on Windows and Linux or keep the system part apart: see [PLANS.md](PLANS.md#linux).
- Errors for the user are exceptions with a Russian text, the interface translates and shows them.
- Add a new interface text to the dictionary `src/ui/i18n.js` at once, a HUD text to `src/app/lang.cpp`.
- Text gets into the page through `h()`, not `innerHTML`: names come from mods.
- Colour means data: purple, green and yellow are time, red is danger.
- Colours in the strip of the race page, settled with the owner: G-force white, drift blue (yellow from 9°), clutch grey.
- The version is in `CMakeLists.txt`. Changes go to `CHANGELOG.md`, documentation into the same commit.
- Documents, commits and release notes are in English. When you change `README.md` or `docs/USER-GUIDE.md`, change the Russian copy too.
