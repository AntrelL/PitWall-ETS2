# Garage: car mods and setups

## Which cars are listed

The program reads the mod folder of the game and the folders added in "Garage". A car is a package that contains
`def/vehicle/truck/<id>/data.sii` and at least one chassis. Helper mods have no such file, so they are not listed.
If a helper mod replaces parts of a car, the values are taken from it.

HashFS archives of versions 1 and 2, zip files and unpacked folders are read, also a `.scs` inside a zip, as mods are often downloaded. The game does not read
those, so the garage says that the archive has to be unpacked; an unpacked copy of the same car is preferred.

## Encoded files

Some authors encode their `.sii`. The program does not decode them and shows such a part as unchangeable.
Often there is an open copy next to it: the parts of the Porsche 992 are open in the package `992 GT3 RS_Def.scs`, so all of it can be tuned.

## How a setup gets into the game

1. The engineer creates a setup and changes values. The core checks the limits: `setupFields()` in `src/core/garage.cpp`.
2. "Install in the game" builds the mod `pitwall_setup.scs` in the mod folder. It holds copies of the part files with new numbers,
   the rest of their text is kept. The car mod itself is not changed.
3. In the mod manager "PitWall Setup" goes above the cars.
4. The game opens the mods anew whenever a profile is loaded (seen in `game.log.txt` of 1.62.4.2): leave the profile, install, load it again. No restart is needed.

The game is strict about whole numbers: `max_steering_angle: 35.0` makes it drop the file, and a car without its chassis crashes it. Such fields are `Field::Whole`.

The plugin reports the rev limit, gear ratios and final drive of the car the driver is in. From them the program tells what is
really fitted: the setup, factory values or another mod. Torque, weight and physics are not visible in telemetry.

## Presets and history

A preset is a setup without a car (`presets` in `garage.json`). "Use" makes a new setup of the chosen car from it, whole or only some parts (engine, gearbox,
chassis, physics). What the car cannot take is named: axles must be as many as the car has, and an encoded part takes nothing. The numbers are copied as they are,
so the torque of a truck is also a truck's torque in a small car.

Every change of a setup keeps who made it, when and the previous value (`history`, the last 60). Several steps of one value within a minute are one change.
Rules: `presetFor()` and `keepHistory()` in `src/core/setups.cpp`.

## Rev zones

`revZones()` in `src/core/garage.cpp` calculates them for the engine the game reports, with the values of the setup if it is really fitted:

- green begins at the revs that remain after shifting up at the yellow line (average step of the gears, without the first one),
  but not before the engine reaches 90 % of its peak torque;
- yellow begins at the power peak, but between 60 % and 92 % of the limiter;
- red is the last 3 % before the limiter.

A car without a known torque curve gets 60, 92 and 97 % of the limiter. Own values are stored in `garage.json` and never go into the mod.

## Setups from the command line

`build\car.exe` works with the same `garage.json` and the same rules (`src/core/setups.cpp`). It answers with JSON. A running program takes
changes over within a second, also the ones made by an editor, and shows them to the engineer.

```
car.exe list                                      what is installed, warnings
car.exe show porsche992                           factory values, changes, zones
car.exe fields                                    what can be changed and the limits
car.exe set porsche992 engine.torque=3000 transmission.differential_ratio=4.1 --setup Rain
car.exe set porsche992 engine.torque=factory      back to the value of the mod
car.exe zones porsche992 auto                     or: zones porsche992 5200 7800 8700
car.exe export porsche992 > porsche992.json       keep it, edit it
car.exe apply porsche992.json
car.exe preset porsche992 Wet                     saves the setup in use as a preset; car.exe presets lists them
car.exe take bte39 Wet engine physics             a new setup of another car from it, only these parts
car.exe install porsche992                        writes the mod, the driver must be out of the profile
```

The usual order for a new car: `list`, `show` (read the warnings), `set`, `show`, `install`. Zones need nothing: they are calculated, and set by hand only
when the calculation does not suit. `--demo` works with the demo data, `--data` and `--mods` with any folders.

## Physics

`def/vehicle/physics.sii` (`physics2.sii` in some other versions of the game; brakes, dampers, anti-roll bars, tyre slip) is one file for all cars.
The game has no downforce. What replaces it belongs to one car: `grip_factor` of its tyres, `cog_height`, `sway_bar_stiffness`, `caster_angle` and `suspension_damping_factor`
of its chassis. Most mods leave them out and get the values of a truck. With them a car can have its real mass.
Setups start from the file of the game itself. Some car mods bring their own copy and with it change every other car while they are on; "PitWall Setup" above them wins.
The setup of the car installed last is in effect.

## What was checked

Porsche 992 GT3 RS, BMW M5 E39, BMW M5 F90 and Peterbilt 379 are read, setups are built, gear ratios decrease.
In the real game 1.62.4.2 the Porsche 991 and BMW M4 mods load and "PitWall Setup" is accepted without errors (2026-12-29); whether a setup is confirmed by telemetry is still to be checked. Older mods may need an update.

To check your own mods, `core-tests.exe --garage <folder>` prints the list, and `--selftest mods` walks the interface
through the mods in `<data>/demo/mod`.
