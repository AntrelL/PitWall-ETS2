# First session with the game

The first session took place on 2026-12-29 and covered steps 1, 4 and most of 2; what is confirmed has a tick in the roadmap. This is the order for the first evening with the
real Euro Truck Simulator 2 **1.62.4.2**. Each step needs the ones before it. Write results into the list in [ROADMAP.md](ROADMAP.md).

## 1. Prepare

1. Install the game, start it once without mods, create a profile, close it. Keep a copy of `Documents\Euro Truck Simulator 2`.
2. PitWall → Settings → "Find" → "Install plugin". Start the game, answer "OK" to the question about SDK features.
3. `Documents\Euro Truck Simulator 2\game.log.txt`: `[PitWall] telemetry plugin ready`, no `channel is not available`.
4. The state at the top right goes "Game is loading" → "Connected"; "Pause" in the menu of the game.

## 2. Telemetry, with any truck

| Look at | Expected | If not |
|---|---|---|
| Position | The car is in the right city, moves the right way, north is up | `geometry.h`, signs in `plugin.cpp` |
| Settings → "Game", after a minute of driving | Accuracy below 1 ms | position and clock come from different frames: `timing_check.h` |
| Speed, revs, gear, pedals, steering | Same as in the game, steering right goes right | channel names, `docs/SCS-SDK.md` |
| Slip, straight at a steady speed and in a slow bend | 0 to 2 % | `measureSlip()`: wheel positions, unit of the wheel speed |
| Slip, full brake without ABS and wheels spinning on grass | lock-up and wheelspin at the right wheels | order of the wheels |
| G-force | braking up, left bend to the right | signs in `storeAcceleration` |
| Drift | no arrow on a straight road; sliding in a left bend the arrow leans to the right | `drift_` in `app.cpp` |
| Lamps on the race page | indicators one by one, hazard lights, low and high beam, parking brake as in the truck | channel names in `plugin.cpp` |
| Reverse and neutral | "R" and "N" | sign of the gear channel |
| Clock on the map | "in game" as in the truck | `gameMinutes` |
| Pause, loading a save, teleport | no false crossing, a run is aborted when it should be | `epoch`, `RaceEngine::feed` |

Save a run and keep its file: it is the first real data and a good test for the future.

Then the driver's phone: Settings → "Turn on" for phones, scan the QR code, try "Classic" and the dials in both ways up. The needles must follow without a visible delay.

## 3. Race

1. Record a short circuit by driving, split it into sectors, drive three laps. Compare one lap with a stopwatch: this finds gross errors only.
2. Standing start: is the drawing of the place true? The reported reference point may not be the middle of the car. Then `drawCar()` and `gridSlot()`
   need the offset, which can be taken from the wheel positions.
3. False start, a missed line, driving beside a line.
4. HUD in a borderless window. Start sounds and radio with the game in front.

## 4. Things that write

Only with the copy from step 1 at hand, first on an empty profile.

1. "Enable console", then time of day and weather. The console must open under the Russian keyboard layout.
2. Money and level: text format, save, apply, load, look at the level.

## 5. Cars

1. One car mod, for example the Porsche 992. Does it load in 1.62.4.2 at all? Read `game.log.txt` for errors.
2. A setup with an obvious change (final drive), leave for the main menu, "Install in the game", load the profile again. The garage must say that the setup is confirmed.
3. Position of the axles, rev zones and slip once more: mods number wheels in their own way.

## 6. Radio

1. Real microphone: "Mic test", then two computers. The talk button inside the game, also on the wheel.
2. The page of the radio says that the real sound of the game is heard. Is it right behind the voice with the slider at 50 %?

## 7. The driver's Linux computer

Repeat steps 1–3 and 6 there: Proton, Zen Browser, wheel. [LINUX.md](LINUX.md) says what works differently.
Then an evening with two computers, and only after it the connection over Steam.
