# User guide

**English** · [Русский](ru/USER-GUIDE.md)

## Connecting the game

Settings → "Find" looks for the game in the Steam libraries. If it is somewhere else, choose the folder with "Browse":
it must contain `bin\win_x64\eurotrucks2.exe`. Then press "Install plugin" and restart the game.
The plugin is the file `bin\win_x64\plugins\ets2-pitwall.dll`. On Linux everything is the same: the plugin works inside Proton.

The state of the connection is at the top right:

| Text | Meaning |
|---|---|
| No game | The game is closed or the plugin is not installed |
| Game is loading | The plugin works, there is no car yet |
| Pause | The game is paused, the run clock stands too |
| Connected | Data is coming |
| Update the plugin | The game has a plugin of another PitWall version |
| No connection to the driver | You are the engineer and the driver's computer does not answer |

## Driver and engineer on different computers

The driver opens access in the settings and sends the invitation, the engineer pastes it. Details: [REMOTE.md](REMOTE.md).

## Windows and monitors

Settings → "Arrange windows" arranges the windows at once: the race on the wide monitor, telemetry on the second one.
The arrow button at the top opens the current section in a new window, F11 is full screen, Alt+1…9 switch the sections.
Windows are linked: a track chosen in one changes in all. Closing the main window, the one opened first, closes all of them;
they come back in their places next time.

### Your own panels

A panel is a window of any size with only the instruments you want. "Settings" → "Your own panels" → "Open the editor".

1. "New panel": take a template (race, dials and others, wide or vertical) or an empty one.
2. Add instruments on the right, drag them with the mouse and pull the corner to resize. Arrow keys move, Delete removes. Instruments never cover each other: a new one takes a free place.
3. An instrument can be a number, a bar or a dial: select it and choose. "Lamps" are lights, hazard, handbrake and warnings of the car; the indicators are separate arrows.
4. Set the size in pixels, or take the size of a connected phone.

5. Choose the look: modern, or classic: a painted metal dashboard, chrome and plain needles, no digits in the instruments. It changes the whole panel, whatever is on it.

**Share.** "To file" and "As text" give the panel to somebody else, "From file" and "From text" add it. The text is one line and fits into a chat.

**The pits and the driver.** While the engineer is connected, the editor has two lists: "Mine" and "Driver's". The second one is on the driver's
computer: the engineer changes the dashboard in the car, chooses what the driver's phone shows, sends own panels there or takes the driver's.
Everything goes through the driver's program, so the phone stays connected only to it, and the engineer does not see its address.

"Open as a window" shows the panel on this computer; its place is remembered, F11 is full screen. "Show on ..." puts the same panel on a connected
phone or tablet. Changes are saved at once and appear everywhere the panel is shown.

### A phone as a dashboard

"Settings" → "Phone as a dashboard" → "Turn on". Point the camera of a phone or tablet in the same network at the QR code, or type the address shown next to it in a browser.
Nothing is installed, and the phone cannot control anything. Every device appears in the list with its size; choose there what it shows: race, dials with needles like in a real car, revs and gear, time, condition of the
car, or one of your own panels. Messages of the engineer cover the lower part of the screen for eight seconds.

Tap the screen to go full screen (iPhones do not allow it) and turn off the automatic lock of the phone. "Change the code" locks out everybody who had the old one.
Use it only in a network you trust: the page is not encrypted. On Windows the firewall may ask for permission once.

## Map

The wheel zooms, dragging moves the map, "Follow car" keeps the driver in the centre. North is up.
In the "Map" section the arrow keys, + and − work too.

| Layer | Source |
|---|---|
| Cities | Read from the files of the game and its DLC. Without the game a built-in list is shown |
| Game roads | Read from the files of the game and its DLC once the game folder is set, with the map mods of the last loaded profile. Ferries and trains are dashed lines. The settings name the map mods in use |
| Driven roads | Recorded by the program while the driver drives |

- The search on the left finds cities, countries, markers and tracks.
- A click selects a place, the right button places a marker. A marker can be pits, a fuel station, service or a hazard.
  A selected marker can be dragged to another place.
- The compass shows the azimuth of the driver. Name and colour of the driver are set below the search. 
- The button in the top left corner opens the layers: every kind of marker, tracks, lines and their names, roads, cities and more. The same panel is on the maps of "Race" and "Engineer".
- "Guide the driver" shows an arrow and the distance on the HUD. When a way along the roads is known, the arrow follows it and the map draws it;
  if the driver leaves it, a new one is found. Otherwise the arrow points straight at the place. It disappears 30 m before the point and during a run.
- Next to the button choose "Shortest way" or "Fastest way": the fastest one prefers motorways. Both keep to one-way roads and take a ferry only when it is needed or saves a lot;
  the distance then says "with a ferry".
- The search also takes coordinates, `x; z`. "Copy coordinates" copies those of the selected place.
- "Ruler" measures the distance along points.

## Telemetry

Charts of the last minute, G-force, wheel slip, temperatures, wear and laps by sector.
The dot in the G-force circle shows where the driver is pushed: up is braking, right is a left turn.

"Ideal" is the sum of the best sectors. "Fuel left" uses the average consumption and the length of the track.

In the car diagram yellow filling from the top is wheelspin, red from the bottom is a locked wheel, the blue dashes show where
the car really goes when it slides. A translucent wheel is off the ground.

## Garage

The cars of your mods are on the left, the one the driver is in is marked. Factory values are read-only: press "New setup".
Changed numbers are blue, with a button next to them that brings the factory value back. The up and down keys change a number,
with Shift ten times faster. Points of the torque curve can be dragged.

"Rev zones" are the colours of the rev counter for this car: working range, time to shift, danger. They are calculated from the engine and
the gears, can be changed without a setup and do not go into the game.

"Presets" keep a setup under a name for other cars: tick the parts and press "Use". "History of changes" shows who changed what, with a button to take it back.

"Install mods" in Settings → Game puts "PitWall Setup" into the game ahead of time, still empty: turn it on and place it above the cars once.

"Install in the game" writes the mod "PitWall Setup". Leave the profile for the main menu first, put this mod above the cars in the mod manager and
load the profile again. The bottom line tells whether the game has confirmed the setup. Details: [GARAGE.md](GARAGE.md).

## Team

"Members and race" holds the teams: name, colour, box, drivers and engineers. Tick "here" at the driver who drives on this computer: the name, the colour and the box of
the team are then used on the map, in the pit stop and in the journal. Only your own team is needed, rivals come with the race.

### Race with other drivers

1. One driver presses "Open a race" and sends the invitation. The port is 47802; other networks need the same as in [REMOTE.md](REMOTE.md).
2. The others paste it and press "Join". Everybody needs the same version of PitWall.
3. All cars are on every map; the table with places and gaps is in "Race" and here. Engineers see it through their driver.

The clock of each run is its own: gaps compare the times at the same line, so drivers can also start one after another.

**Common start.** The one who opened the race chooses a track with a standing start, a number of laps and enough places on the grid, and presses "Gather for the start". Everybody
gets the track (it is added to "Tracks" when it is new) and a place. When all stand still in their places, the lights come on for everybody at the same moment; "Start without
waiting" leaves out those who are not ready. Leaving early costs 5 s, nobody waits for a second try. Whoever is still driving a run joins after it.

When the last one has finished or retired, the result is saved by everybody: "Team" → "Results". "End the race" does it earlier, the rest are retired.
A rival gets only the place, times, laps, stops, name, team and car. Team mates enter the same "Team key" and also see fuel and damage of each other; this part is
encrypted, the one who holds the race cannot read it either.

### Money

A journal of money: driver, car, kind, amount, comment, with totals for the team, every driver, car and kind. A prize is added, everything else is subtracted;
a sign typed before the amount decides otherwise. The program does not read spending from the game yet. "To CSV" saves the filtered table.

## Tracks

A **route** is a line on the map. It is optional but helps to place the timing lines and to find the way.

- "Record by driving": press it, drive the track, press "Finish recording". If the end is near the beginning, the track becomes a circuit.
- "By points": click a few places, the way between them is found along the roads of the game, without the game along the ones the driver has already driven.
  "Way between the points" chooses the shortest or the fastest one. A click on the way adds a point
  in the middle, points can be dragged, the right button removes one. Parts without a known road are straight and yellow. On driven roads a bridge looks like a crossing, so check such places.
  If a part of the route is on a ferry, the program says so: add points to keep it on roads.
- "Draw": click along the road, a double click or Enter finishes.

**Lines** are the places where time is taken. The first one is the start. On a circuit it is also the finish, on a track from A to B
the finish is the last line.

- "Split into sectors" spreads the lines evenly along the route. This is the fastest way.
- "Place line": click the road and the line turns across it by itself. Drag to set the direction by hand.
- "Line at the car" places a line where the driver stands, with the heading and height of the car. Use it on bridges and junctions.
- A line can be dragged, the circle in front of it turns it. The small arrow shows the driving direction.

Ctrl+Z and Ctrl+Y undo and redo, Ctrl+S saves, Delete removes a line.
Changing the lines of a saved track starts its records over: old times cannot be compared with new ones.

**Starting grid.** One slot is enough for solo runs. Slots, distance to the line, accuracy and spacing are set for each track.
With several slots choose the driver's one in "Race" before the start.

**Rally.** Choose the type "From A to B": the first line is the start, the last is the finish, the ones between are splits.
"Reverse track" turns the stage around.

"To file" and "From file" move a track to another computer.

## Driver

The driver starts the same program and chooses "Driver" in "Settings". One screen shows what is still missing: plugin, game, access for the engineer,
radio. It also has the invitation for the engineer, the talk button and the log. The program can be minimised while driving.

## Radio

1. Turn it on in "Radio" on both computers and choose the same frequency. Six channels keep their frequencies.
2. Hold the talk button, speak, release. It is right Ctrl; "Assign" takes any key, mouse button or wheel button, and it works inside the game.
3. While somebody talks to you the channel is busy: two cannot talk at once. A transmission ends after 60 seconds.

| Setting | What it does |
|---|---|
| Listen to all channels | Hears all six. For 6 seconds after a call you answer on the channel it came from |
| Interference | Hiss of the set, from clean to rough |
| Car noise | Only for the driver: the real sound of the game behind the voice while you talk, with everything you hear in it, music too. When the game cannot be heard, the program makes engine and wind from revs, throttle and speed. The line under the slider says which. 0 turns it off |
| Squelch | Silence between transmissions. Without it the air hisses |
| Signal fades with distance | Needs a "Pits" marker on the map: clear up to 800 m, then more and more noise, drops out towards 6 km |
| Beep at the end | Tells the other side that you have finished. Racing teams do without it |
| Start signals | A double low beep means get ready, five short ones are the lights, a long high one is the start |
| Computer voice | For trying things alone, off by default. In a race only live people are heard |

"Mic test" plays your own voice the way the radio sounds. If the microphone is pulled out, the program takes the system one and returns to yours later.
The speaker at the top right is the common volume of the program. How it works inside: [RADIO.md](RADIO.md).

## Log

Events of the race and short lines typed by the engineer or the driver, the same on both sides. A line of the engineer is also shown on the HUD.

## Race

The corner of the map shows the time of day on this computer and in the game. 24 or 12 hours: "Settings" → "Clock".
Under the gear and the speed are the lamps of the car: lights and indicators, below them the parking brake and warnings. Low beam is green and
high beam is blue, as in real cars. The round instrument shows the G-force, where the driver is pushed to, with the way of the last two seconds;
the rings are 0.5 and 1 g. The drawing of the car always looks up. When the car slides, a dashed arrow shows where it
really goes; its angle from the nose is the drift: blue from 4°, yellow from 9°, with the number below. A yellow wheel spins, a red one is locked.

1. Choose the track at the top right and press "Wait for start".
2. The driver follows the hints to the start. **Standing** start: stop straight in the grid slot. The drawing on the
   right shows the engineer where the car is relative to the slot: metres left, side and angle. The driver's own HUD and page show what to do instead.
   After 2 seconds five red lights come on one by one, then all go out: that is the start.
3. **Flying** start: the clock starts when the car crosses the line.
4. After the finish the run is saved and the program waits for the next start.

Sector colours: **purple** is the best time ever on this track, **green** is faster than the reference, **yellow** is slower.
The reference is the best valid run unless you choose another one under the table.

## Runs

A click on a row opens the replay. Column headers sort. Deleted runs come back with the button in the message;
they stay in the `trash` folder for 30 days. Tick two runs and press "Compare".

In the replay Space plays and pauses, the arrow keys move by a second, the charts follow the mouse.
Charts are drawn over distance, so you see where on the track time was lost.

"Progress" at the bottom shows how the time changed from run to run. A click on a point opens the replay.

## Engineer

"Edit messages" sets your own quick buttons, one per line.

The HUD is drawn over the game, so the game must run in a borderless window. It does not catch the mouse.

On Linux there is no HUD and no world commands yet. World commands are typed into the console of the game like on the keyboard. Close the game first and press "Enable console":
`g_developer 1` and `g_console 1` appear in `config.cfg`, the old file stays as `config.cfg.pitwall.bak`.

### Pit stop

1. On the map place a marker, choose the type "Pits". The dashed circle around it is the box, 12 m by default. Without such a marker the work can be done anywhere.
2. "Engineer" → "Pit stop": choose the fuel (full tank, so many litres, or enough for so many laps), repair and a setup. The time and the price are shown at once.
3. "Call in" tells the driver. When the car stands in the box, the work begins by itself; "Begin work" starts it by hand.
4. The driver saves and leaves for the main menu, waits for "Work done" and loads the latest save.

The clock of the run stands meanwhile and then goes on: only the calculated time of the work is added, not the time the game needs to load. A driver who leaves
the box before the work is done gets nothing. The stops are listed in the replay, the costs go into the journal of the team. Time and prices are in "Pit stop rules".

If the driver had saved before the work began, press "Use the existing save". The save has to be in the text format, see "Money and level"; a copy
`game.sii.pitwall-pit.bak` stays next to it.

## Money and level

These cards are in "Settings".

1. Close the game and press "Enable text format".
2. Start the game, load the profile and save.
3. Leave to the main menu or close the game, then press "Refresh list" in PitWall.
4. Set money and level, press "Apply" and load this save in the game.

A copy `game.sii.pitwall-<date>.bak` stays next to it. To go back, rename it to `game.sii`.
For profiles in Steam Cloud turn the cloud off, otherwise Steam may bring the old file back.

## Language

Settings → "Language". The program starts in English.

## Updates

The program looks for a new version at start and every 6 hours. If there is one, the "Update" button appears at the top:
the program downloads the file, checks it, replaces itself and opens again. An update does not start during a run.
The plugin in the game is updated by itself when the game is closed.

## Where the data is

`%LOCALAPPDATA%\PitWall-ETS2`, on Linux `~/.local/share/PitWall-ETS2`. Copy this folder to move everything to another computer.
