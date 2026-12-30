# Changelog

## 0.12.0 — 2026-12-30

Races of several drivers, the radio with the sound of the game and routes over ferries. Tried in the demo mode and by tests, not yet in the real game or over the internet.

- Teams: name, colour, box, drivers and engineers in the section "Team".
- Race with other drivers: one opens it, the others join with an invitation. All cars on every map, places and gaps in a table.
- Common start: the track and the places on the grid reach everybody, the lights come on at the same moment, a false start costs 5 s.
- Results of races are kept by every participant in "Team" → "Results".
- Rivals get only place and times. Team mates with the same key also see fuel and damage; this part is encrypted.
- Radio: the engineer hears the real sound of the driver's game behind the voice, on Windows and Linux. The made-up engine stays for the case that the game cannot be heard.
- Map: roads of map mods, taken from the profile the game loaded last. Ferries and trains are on the map and in routes, one-way roads in Britain have the right direction.
- Map and tracks: a choice between the shortest and the fastest way. A way to a city is found even when its middle is not on a road.
- Pit stop inside a race: a box on the map, the driver is called in, the clock stands while the game saves and loads, and only the calculated time of the work is added.
- Pit stop: fuel by litres or for a number of laps, repair, a setup; time and price are shown before the stop, the costs go into the journal, the stops into the replay.

## 0.11.0 — 2026-12-29

The first version tried in the real game, 1.62.4.2. New and not tried there yet: the pit stop and installing a setup from the main menu.

- Map: all roads of the game with its DLC, read from the game files. Routes and guiding use them, also where nobody has driven yet.
- Map: cities come from the game files too. The real coasts and borders are gone, they did not match the game.
- Money and level: text saves that game 1.62 encrypts can be changed.
- Garage: brakes, dampers, anti-roll bars and tyres work in game 1.62, which keeps them in another file. New: tyre stiffness, flywheel inertia, cabin mass.
- Garage: values of one car that most mods leave out: tyre grip, centre of gravity, anti-roll bar, dampers, caster, brake discs, drag, shift time.
- Engineer: a pit stop. While the driver is in the main menu, one button installs a setup, repairs the car and fills the tank.
- Garage: a setup can be installed while the driver is in the main menu, the game need not be closed.
- World of the game: buttons for traffic alone, for the stability of the car while driving, and to turn the console off.
- Settings: "Install mods" puts the mod for car setups into the game ahead of time. Without setups it stays there empty.
- Garage: files with long paths inside game and mod archives are found.

## 0.10.0 — 2026-12-29

- Tracks: "By points" finds the route along driven roads through the places you click. Points can be dragged, added in the middle and removed.
- Map: the driver is guided along known roads, on the HUD and on the maps, and a new way is found when they leave it.
- Garage: presets carry a setup to other cars, whole or in parts. Every change of a setup is kept with its author and can be taken back.
- Garage: cars inside a downloaded zip are found too.
- Team: a journal of money with totals by driver, car and kind, export to CSV.
- Rev counter: divisions of one colour each with a scale in thousands. The zones of the car are always visible and the upper ones get more room, low revs no longer shine white, and the scale ends with the limiter of the car. The demo car revs to 8000.
- Your own panels: an editor for windows of any size with numbers, bars, dials, indicators and warning lamps. Shown as a window on this computer or on a phone. Instruments never cover each other. Two looks: modern and classic.
- Panels can be shared as a file or a line of text. The engineer changes the dashboard of the driver, also on the phone in the car.
- A phone or tablet as a dashboard: scan the QR code in the settings, or type the address. Ready layouts, one of them with needles like in a real car, or your own panel, chosen for every device. Nothing is installed.
- Russian: "пилот" instead of "гонщик" everywhere.
- Race: lamps of the car (indicators, lights, parking brake, warnings) and the G-force. The G-force is also an instrument for panels.
- The drift on the drawing of the car has a number and no longer blinks.
- Race: time of day on the map, on this computer and in the game, 24 or 12 hours. The clock is also an instrument for panels.
- Map: coordinates can be typed into the search and copied from any place.

## 0.9.4 — 2026-12-29

- Map: a panel of layers in the top left corner, also in "Race" and "Engineer". Every kind of marker, tracks, timing lines, their names, roads, cities and more
  are switched one by one. The list of checkboxes at the bottom of the "Map" section is gone.
- Radio: at the edge of the range the voice drowns in noise and drops out now and then, instead of being chopped many times a second.
- Radio: the burst of noise at the end of a transmission is short and quieter than the voice, clicks are less sharp.
- Radio: hills and buildings make the signal better and worse along the way.
- All texts reviewed in Russian and English: usual terms, the same form for the same kind of text.

## 0.9.3 — 2026-12-29

- Radio: a microphone that is pulled out or plugged in while the radio is on is noticed. The transmission ends, the chosen microphone comes back by itself.
- Radio page uses the whole width of a wide monitor.
- English: the chart of the gear is called "Gear" again, not "Transmitting".
- User guide: own sections for the radio, the driver and the log. A step-by-step plan for the first session with the real game.

## 0.9.2 — 2026-12-29

- Radio: the way through the air is calculated like a real FM link. A weak signal hisses, clicks, flutters with the speed of the car and breaks up
  instead of getting quieter.
- Radio: engine and wind are heard behind the driver's voice, following the revs, throttle and speed. "Car noise" sets how much.
- Radio: the driver's microphone sounds like one in a helmet, the engineer's like a headset.
- Radio: the beep at the end of a transmission is off by default, racing teams do not use it.

## 0.9.1 — 2026-12-29

- Timing: the front axle crosses the lines, so cars of different length are timed alike.
- Timing: braking and acceleration between two frames are taken into account, the error of the calculation is below 0.01 ms.
- Timing: a note in the run when telemetry was interrupted on a line; the settings show the accuracy measured in the game.
- Common volume in the top bar for the radio, signals and voice. The sound starts four times quieter than before.
- One common log for the engineer and the driver: events and short lines typed by either side.
- The computer voice is off by default: the driver hears the engineer and the start signals. When it is on and the system has no Russian voice, it speaks English.
- Radio: bursts of noise no longer overload the loudspeaker.
- Wheel slip takes the bend, the real speed of the body and the rolling radius of a loaded tyre into account: rolling wheels no longer seem to slide.
- Map: a new look of the car, the timing lines, the chequered start line and the trail behind the car. Arrows of direction are shown only in the track editor.
- Start: the engineer reads where the car is relative to its place, the driver what to do.
- Telemetry section: the name of the car no longer moves with the figures of the revs.
- Map: a selected marker, for example the pits, can be dragged to another place.
- The plugin has a new data format. PitWall replaces it by itself when the game is closed.

## 0.9.0 — 2026-12-29

- Linux: `PitWall-ETS2-linux`, one file for any x86-64 distribution, for the game run by Proton or Wine. The interface opens in a window of the
  usual browser: Zen, Firefox, Chrome, Chromium and relatives. The HUD and typing into the game console are not there yet.
- The driver and the engineer may use different systems.
- Radio: the signal gets weaker away from the "Pits" marker on the map. Can be turned off.
- Radio: "Listen to all channels". A call is answered on the channel it came from.
- Start by ear: a double beep to get ready, one for each light, a long high one for the start. The sounds are ordered ahead of time, so they do
  not come late because of telemetry or the sound card.
- Radio works with any sampling rate of the sound card.

## 0.8.0 — 2026-12-29

- Radio between the driver and the engineer: push to talk, one speaker at a time, frequencies and six channels, sound of a real set with
  squelch, hiss and roger beep. The talk button is a key, a mouse button or a button of the wheel and works inside the game.
- The driver can play without the HUD: a voice says the metres to the place on the grid, laps, warnings and the engineer's messages, the start lights beep.
- Driver mode: the same program with fewer sections and one screen that shows whether everything is ready, the invitation and the radio.
- The race map has a compass, too.
- Damage has a heading in the car panel.
- `car.exe` sets up cars and rev zones from the command line; a running program takes the changes over at once.

## 0.7.0 — 2026-12-29

- Starting grid: exact places instead of one large box. One place in the middle by default, up to 20 in two columns. The distance to the
  line, the accuracy and the spacing are set for each track. The grid follows the bends of the route.
- Start guide: a drawing to scale with a 1 m grid, the car, its place, the line, and how far to go forward, sideways and turn.
- The engineer chooses the place on the grid. Records are kept for each place, because the way to the line differs.
- Rev zones for every car: white, green, yellow and red, calculated from its torque curve, gears and limiter. They can be set by hand in the garage.
- Percentages of pedals and steering no longer flicker. Bars, charts and recordings stay exact; the calming can be turned off in the settings.
- Close up, the map shows the car in its real size and the road in its real width.
- Map: a compass with the azimuth of the driver, coordinates on the grid, position and heading of the car, length and record of a track.
- Markers of the map have types: pits, fuel station, service, hazard. They are shown in the race too.
- The car moves smoothly on the maps and in the start guide instead of jumping from one received position to the next.
- Captions of lines, markers and drivers on the maps are small plates instead of outlined bold text.
- The driver has a name and one of eight colours on the maps.

## 0.6.1 — 2026-12-29

- The program starts in English. Russian is one click away in the settings; an existing installation keeps its language.
- Documentation and release notes are in English, the readme and the user guide also in Russian.
- Professional terms in both languages: slip panel, garage, runs and messages. The glossary is in `docs/DEVELOPMENT.md`.
- Small numbers are easier to read: another font, larger pedal percentages, quieter units.
- Smooth transitions: sections, menu, windows, messages, buttons, "Show all" on the map. They follow the Windows setting that turns animations off.
- Demo: the car no longer gets stuck just past the start line, and it waits until the window has loaded.

## 0.6.0 — 2026-12-29

- Driver and engineer on different computers: connection by IP with an invitation and encryption. Timing and recording stay with the driver.
- Tracks and runs are copied to the engineer, who can view and edit them without a connection.
- A button opens an engineer window to try this on one computer.
- Percentages of throttle, brake, clutch and steering next to the bars, on the telemetry board and in the replay.
- The repository is public under the MIT licence. Updates no longer need GitHub CLI.

## 0.5.0 — 2026-12-29

- "Garage": cars from mods, setups of engine, gearbox, chassis and physics, charts of torque and speed by gear.
  A setup is installed as a separate mod, the car mod is not changed.
- The program shows which car the driver is in and which setup it really has. Changing the car is logged.
- English language: the whole interface and the HUD.
- Map: smooth lines without corners and steps, even track edges, coasts, a chequered start line.
- Program icon and clear window titles.
- New plugin: it is replaced together with the program if the game is closed.

## 0.4.0 — 2026-12-29

- "Map": cities of the game, coasts and borders, search, markers, a ruler, guiding the driver to a point.
- "Telemetry" for the second monitor: charts, G-force, laps by sector.
- Several windows: the layout over the monitors is remembered, data is common.
- One-click updates.
- The track is coloured by sectors, rev scale, records, ideal lap, fuel left.
- Progress over runs, own quick messages to the driver.
- Slip of every wheel, drift and clutch: live, in charts and in the replay.
- Excursions: a warning and an arrow back. A line passed in the oncoming lane or on the roadside counts.
- The HUD arrow follows the route instead of pointing straight at the line.
- Rally tracks from A to B, reversing a track, a demo stage.
- "Profile" moved to "Settings", screens are denser and checked at 16:9 and 5:4.

## 0.3.0 — 2026-12-29

The program was rewritten.

- Fixed: the plugin was built with wrong SDK headers and received no telemetry.
- Added: map, track editor, timing, start lights, archive of runs, replay, comparison, HUD, world commands, money and level, demo mode.
- Changed: new interface, data in `%LOCALAPPDATA%\PitWall-ETS2`, building without Visual Studio.
- The plugin of version 0.2.0 is not compatible and has to be updated in the settings.

## 0.2.0 — 2026-04-04

Telemetry plugin and the first dashboard.
