# Race rules

Implementation: `src/core/race_engine.cpp`, constants: `src/core/race_engine.h`. The main rules are checked by `tests/core_tests.cpp`.

## States

`noTrack` → `idle` → `approach` → `staged` → `lights` → `running` → `approach` again.
A flying start skips `staged` and `lights`.

## Standing start

- The grid has 1 to 20 places. One place is in the middle of the road; more of them stand in two staggered columns, a quarter of the line
  width from the middle. Several places follow the bends of the route.
- By default the middle of the car stops 4 m before the line, with an accuracy of ±1.5 m in both directions. All of it is set per track.
- Conditions: the reference point of the car is within the accuracy of its place, the heading is off by 10° at most, the speed is below 0.3 m/s.
- After 2 s the countdown begins: five lights, one a second, then a random pause of 0.4–2.5 s, then the lights go out.
- The clock starts when the lights go out, not when the car moves.
- By ear: a double low beep one second before the first light, a beep for each light, a long high one for the start. See [RADIO.md](RADIO.md#start-signals).
- Reaction is the time until the car has moved 0.2 m.
- False start: more than 0.3 m before the lights are out. The car must return to its place; the number of false starts is stored in the run.

## Flying start

The clock starts when the car crosses the start line in the right direction.

## Lines

- A line reacts only to crossing in the direction of its arrow.
- The next line in order also counts when passed beside it, up to 30 m from its edge. The oncoming lane or the roadside does not
  spoil a run, but a note is kept. Other lines react only within their width.
- If the height of a line is known ("Line at the car"), the difference in height must be below 7 m.
- The front axle crosses the line, as with the light beams of a real race. The game tells its position for every car, so cars of
  different length are timed alike. The start place is still measured from the reference point of the car.
- The moment of crossing is calculated between two frames from the way and both speeds. Compared with the exact solution the error is
  below 0.01 ms at 20 to 144 frames per second, also under full braking (`exactTimes()` in `tests/core_tests.cpp`).
- All lines, laps and the finish use the same code and the physics time of the game. Network, screen and sound have no influence.
- If telemetry was interrupted for more than 0.25 s on a line, the run gets a note that this time is approximate.
- Settings → "Game" shows the accuracy measured in the game: whether position and clock belong to the same moment (`timing_check.h`).
- Crossing a line backwards gives a warning and does not spoil the run.
- A line already passed, for example after turning around, does not count.
- Reaching the next line without the previous one marks it as missed; the lap and the run are not valid.

## Route and excursions

- The route is saved with the track. The game navigator is not used, so the route cannot recalculate itself.
- The route does not affect time, only the lines do.
- More than 40 m from the route is an excursion: a warning, a note, and the HUD arrow leads back. Closer than 20 m is a return.
- Otherwise the arrow points at the route 1.5 seconds of driving ahead, at least 30 m.
- Without a route the arrow points straight at the next line and excursions are not tracked.

## Laps and finish

- Circuit: the start line closes a lap. Leaving the grid through it is not a lap, and lines between the grid and the start do not count.
- 0 laps means no limit: the run ends with "Stop the run". Complete laps count.
- A track from A to B (rally) ends at the last line.

## Pit stop

- The work begins when the car stands inside the circle of a "Pits" marker. From then on the clock of the run is held.
- The game takes repair and fuel only from a save, so the driver saves and loads. A lost connection, another clock of the game and a new place up to 60 m away do not abort a held run.
- After loading the run is charged with the calculated time: preparation, litres by the speed of the pump, per cents of damage, change of the setup, one after another (`planStop()`).
- Leaving the box early costs the real time and brings nothing. Loading before the work is done costs no time and brings nothing. A save from another place aborts the run.
- What the pits add is not counted as consumption or damage of the run.

## Not finished

A run is aborted when the engineer stops it, the connection to the game is lost, the game reloads or the car teleports
(a jump of more than 15 m beyond what is possible at 120 m/s). Aborted runs shorter than 10 seconds are not saved.

## Reference and records

- Only runs of the same track and the same revision are compared. The revision grows when the lines, the type of the track or of the start, or the distances of the grid change.
- The record is the best valid time with the same number of laps from the same place on the grid. For runs without a limit it is the best lap.
- A best sector may come from an invalid run, but not right after a missed line.
- Live gap: the closest point of the reference is found and the time there is compared.
