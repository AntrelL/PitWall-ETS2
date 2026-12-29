# Detailed plans

What the owner has asked for and how to do it. Order and status: [ROADMAP.md](ROADMAP.md).

## Linux

Works since 0.9.0, see [LINUX.md](LINUX.md). Left:

- a window over the game (HUD) through X11; until then the engineer on the radio does this work;
- typing commands into the game console;
- a test on the driver's computer: real Steam with Proton, Zen Browser, wheel, microphone.

## Radio

Done, see [RADIO.md](RADIO.md). Left:

- **The real sound of the game behind the driver's voice** (asked for by the owner on 2026-12-29). The microphone in the car should pick up what
  the driver hears: the engine of the chosen car, tyres, wind, rain. Now `Radio.cabin()` makes engine and wind from the telemetry; that stays only
  as a substitute when the game cannot be captured.
  - Windows: capture of the sound of one process (WASAPI process loopback, Windows 10 2004 and newer), so the radio itself does not get in.
  - Linux: the stream of the game in PipeWire or PulseAudio, not the monitor of the whole output, for the same reason.
  - Mixed in before the compression, only while the talk button is held, with the slider "Car noise".
  - The same capture gives the sound for the video recording and the live camera.
- With several drivers: channels of a team, and one of the race control for all. See [Teams](#teams-and-what-a-rival-may-see).

### Edge of the range

The owner listened to the sample on 2026-12-29: at the edge of the range (the 4th take of `build/radio-demo/radio-demo-2.wav`, `weak` 0.9 at 52 m/s)
the voice is cut off in an artificial way. The probable cause is the squelch in `Set.next()` of `radio.js`: it follows the fast fading, so it
switches several times a second, and between the switches there is complete silence. To try:

- a squelch with a hang time of 150–250 ms and more distance between closing and opening; it judges the average signal, not every fade;
- before it closes the noise rises and swallows the voice, then the short burst, as at the end of a transmission;
- slow shadowing (hills, buildings, some seconds long) on top of the fast flutter: fewer but longer dropouts, with a readable voice between them;
- a softer way from "noisy" to "gone" over the distance, so most of the range has hiss and clicks and only the last part breaks up.

Compare with recordings of real FM sets, render the four takes again (`.tools/checks/voice/run.py`) and let the owner listen before a release.

## Extra screens: phones, tablets, small displays

The driver puts a phone behind the wheel and sees a dashboard; the engineer may use any spare screen the same way.

- A device opens an address of the driver's (or engineer's) program in its browser, nothing is installed. A QR code with the address and
  a key is shown in the program. This is the same local server Linux needs, so it comes together with it.
- The list of devices: name, resolution and orientation, taken from the device itself or typed in. Each has its own layout.
- Layout editor in the program: a frame with the proportions of the device and widgets that snap to a grid and to each other: revs with the
  zones of the car, gear, speed, lap time and gap, flags, fuel, temperatures, damage, start guide, map, radio state.
- The device shows only the layout, full screen, and cannot control anything.
- Low delay: a separate small binary message with the values the layout needs, sent with every frame of the game instead of the 20 per second
  of `live`; over WebSocket with TCP_NODELAY in the local network. The device draws the newest value at once, without the smoothing of maps.
  Goal: under 50 ms from the game to the screen, to be measured.
- Android app (APK), after the browser version: a thin shell around the same page. It finds PitWall in the local network, keeps the screen on,
  hides the system bars and starts the last layout by itself. Updates from the GitHub releases like the main program; Android asks the
  user to confirm each installation. Needs a signing key that is kept outside the repository: without the same key updates are refused.

## Several drivers

- The grid already has places. Names, colours and the compass go through `driversNow()` in `map.js`, which returns a list. Needed: `Link` with several drivers, a race engine for each of them, common lights, positions and gaps.
- The clocks of the computers must be matched for the common start: the lights go out at an agreed moment, not when a message arrives.

### Teams and what a rival may see

Asked for by the owner on 2026-12-29. A race has teams, a team has engineers, one or more drivers and its own pits. Both must work:

- **Two drivers of one team**: a common pit, the engineer sees everything of both cars.
- **Two drivers of two teams**: separate pits and engineers. Of the other team only what a real pit wall gets from race control is visible.

| Data | Own team | Rival |
| --- | --- | --- |
| Place on the map, position, gap in seconds | yes | yes |
| Lap and sector times, best lap, laps done | yes | yes |
| In the pits, number of stops, penalties, retired | yes | yes |
| Name, team, colour, car model | yes | yes |
| Pedals, steering, revs, gear, slip, temperatures | yes | no |
| Fuel, damage, setup, money | yes | no |
| Radio, log, routes and private markers | yes | no |
| Live camera, recorded telemetry | yes | after the race, if that team allows it |

Last rows and the speed trap are a proposal. Consequences for the design:

- **The limit is where the data is sent, not where it is drawn.** A program of a rival never receives the hidden values, otherwise anybody could read
  them from the connection.
- So there are two links: a full one inside the team (as today), and a public one to the **race control**, the program that holds the race. It gets
  position and times of every car and sends the public table back.
- One clock and one timing for all: every driver's own program times the crossings (that is exact to the frame), race control only compares them.
- Settings of a team (drivers, cars, presets, pits, radio channels and key, quick messages) are one record with a revision. Every program of the team keeps
  a copy and works without the others; changes are merged as tracks are today ([REMOTE.md](REMOTE.md#the-engineers-copy-of-the-library)): the newer one wins,
  two different changes are both kept and shown.
- A pit belongs to a team. Repair, fuel and setups work only in the own one. Two cars of one team share it: the second one waits, as in reality.
- Radio channels are kept apart by a key of the team, not only by frequency. Listening to rivals could be an option of the race, as it is in some series.
- Race control sets the rules before the start: teams, laps, track, which data is public.

## Pit stop

The pit box is entered with the same drawing as the place on the grid: `drawBox()` in `race.js` needs only a place and a heading.

- A pit stop is placed on the map and has a radius. The car is in the pit when it stands inside the circle.
- Repair, refuelling and installing a setup are allowed only there. For a setup the last position of the car counts, because the game
  is closed while installing.
- "Recovery" brings the car back to the pit at any moment. The run then ends as not finished and the log keeps the event.
- Without a pit stop on the map there are no limits.
- The SDK only reads, so repair and moving the car need another way. Try in the game, in this order: the developer console (`goto` and
  moving the truck to the free camera), editing the save (`truck_placement`, wear fields) with a quick load, writing the memory.
- The time in the pit and the list of work go into the run.
- Work costs money as in the game: repair by the damage taken away, fuel by litres, tuning by parts. It is charged in the game when the way
  of repairing does so itself, otherwise by PitWall, and goes into the [journal of the team](#team-drivers-their-cars-presets-and-money).
- Refuelling: the driver only stops in the box and turns the engine off, the engineer does the rest. The amount is ordered beforehand
  ("40 l" or "for 12 laps", from the measured consumption). The fuel goes in at the speed of a real pump while the car stands.
  The driver has no interface, so everything is heard: "engine off", "refuelling", litres every ten, "done, go". The engineer sees the
  bar. Starting the engine stops the pump, as leaving too early would. Try first whether the game's own fuel station can be used at any place.
- Pits are markers of the map and can be moved (dragging works since 0.9.1).
- Garages the drivers own in the game appear as bases, read from the save. A list shows or hides each of them, by driver. A base can serve
  as pits, too.

## Voice: only live

Decided by the owner on 2026-12-29: no synthetic voice and no phrases recorded in advance. What the driver hears in a race is a person who talks at
that moment, and the start signals. The computer voice stays an option for trying things alone, off by default.

## Weather

On the map it becomes one more layer next to the compass and the markers: rain by intensity, with a slider for the time ahead.

- The SDK reports neither weather nor a forecast. A truthful forecast is possible only if PitWall controls the weather itself.
- Idea: the program creates rain cells that move over the map. They give a rain map and the probability of rain on the track over time;
  the forecast is uncertain and gets better closer to the event. When a cell reaches the driver, `g_set_weather` is sent.
- To check in the game: values of the command, how smoothly the weather changes, whether typing into the console disturbs driving.
- It would be better to send the command from the plugin instead of the keyboard, if that turns out to be possible.

## Video recorded together with telemetry

- Goal: see the drive and the data at once in the replay, matched exactly. Windows and Linux.
- The driver's computer records. Every video frame needs its moment of the game physics: pairs "frame time — `t` of telemetry" are
  stored next to the video, so a pause or dropped frames do not break the match.
- Windows: Windows Graphics Capture and Media Foundation (H.264 on the video card). Linux: PipeWire or X11 with VAAPI/NVENC.
  A common option is to control OBS through its WebSocket: it works on both systems, but the frame time is less exact.
- Video is large: the engineer gets it on request, and storage is limited by size.
- In the replay the video stands next to the map with a common slider and speed.

### Live camera of the driver

The engineer watches the driver's screen while the run goes on. Capture and encoding are shared with the recording.

- Settings for the connection: size (360p to 1080p), frames per second, bitrate, and "automatic", which lowers the quality when frames queue up.
- Telemetry, timing and voice always go first: video is a third stream of `Channel` with its own limit, late frames are dropped.
- The program measures the free upload before the first start and proposes a quality. About 1–2 Mbit/s is enough for 480p30, 4–6 for 720p60.
- The full-quality file stays with the driver and is copied afterwards, so a poor line spoils only the live picture.
- Every frame carries the physics time, so the live picture and the replay line up with telemetry in the same way.

## Team: drivers, their cars, presets and money

One place that answers "who drives what, with which setup, and what has it cost". Asked for by the user; the details are a proposal.

- **Drivers.** Name, colour (the ones of the map), PC they connect from, cars assigned to them. The basis for several drivers on one grid.
- **Cars.** One model may exist as several cars, each with an owner, its own setup, mileage and damage history. A car can be handed over.
- **Presets.** A setup saved under a name ("wet", "Nurburgring, short gears") that does not belong to one car. It can be copied to another
  car or driver as a whole or by groups (engine, gearbox, brakes, suspension); fields the other car lacks are listed, not silently dropped.
  Every change keeps its author, date and the previous value, so a setup can be compared and taken back.
- **Money.** A journal of entries (driver, car, kind: purchase, repair, tuning, fuel, fine, other; sum; note), totals per driver, per car and
  for the team. What the game reports is written down automatically, the rest by hand.
- **Money and experience in the game** for each driver separately: today `saves.apply` changes the profile on this computer; the engineer
  should be able to do it for the chosen driver over the link, with the same backup and only while that driver's game is closed.
- `car.exe` gets the same commands, because setups will mostly be made by Claude.

## Routes by points

The user marks points, the program finds the way along the roads, as a navigator does. Nobody has to draw a line by hand.

- **Road graph.** Two sources behind one interface: the roads already driven (`RoadMap`, available now) and the network from the game files
  (`base_map.scs`, DLC, map mods; needs the game). Directions, lanes and ferries come only from the second one.
- **Search.** A* between neighbouring points; the points can be dragged, added in the middle and removed, the way is recalculated at once.
  "Shortest" and "fastest". Where there is no road the piece is a straight line and is marked as such.
- **For a track.** Points → way → start and finish → "Split into sectors" (exists already) → manual corrections of the lines.
- **For guiding.** The same way can be sent to the driver without making a track: the arrow, the distance and the voice ("in 300 m left").
  The engineer can change it during the drive. Leaving the way recalculates it here, but never in a race, where the route is fixed.
- Coordinates: a point can also be entered as `x; z`, and copied from any place on the map.

## Race events

Asked for by the owner on 2026-12-29. Needs several drivers on the link and the team accounting.

- **Setup**: solo or several drivers, [one team or several](#teams-and-what-a-rival-may-see), track, laps, kind of start, places on the grid, a car for every driver. A setup can be saved and used again.
- **During the race**: positions, gap to the leader and to the car ahead, laps left, best lap and sectors of each driver.
- **Result**: final places, total time, gaps, best laps, penalties and retirements; kept in the archive.
- **Replay**: all cars on one map and one time axis, the data of any chosen driver, and the camera recording of each of them (see the synchronous
  video); of another team only what it allows. The clocks of the PCs differ, so every recording and trace is placed on the common time of the race.

## Map layer switch

Asked for by the owner on 2026-12-29 for the next session. A button in the top left corner of the map opens a small panel with icons that turn things on
and off: pits, fuel, service, danger and plain markers each by themselves, timing lines and their names, tracks, driven roads, cities, coasts, grid,
compass, trail and names of the drivers; later bases, rain and the roads of the game. Today the layers are a list of checkboxes at the bottom of the left
column of "Map" (`MapLayers` in `map.js`), and markers are only on or off all together. The buttons "Europe", "Track", "Driven roads", "Ruler" are in that
corner now and need another place. The panel should work on the map of "Race" as well.

## Wording of the interface

Asked for by the owner on 2026-12-29 for the next session: many Russian texts sound crooked. Read every text, not only the examples:

- State of a process is a noun, not a verb in the first person: "Обновление…" instead of "Обновляю…". Look for all "-ю…" and "-ем…" forms.
- Usual terms of programs and radios: "Шумоподавление" instead of "Шумоподавитель".
- Same form for the same kind of text: buttons, states, switches, errors, hints. Short, neutral, no colloquial words.
- The owner cannot judge the English texts, so they need the same review against the usual terms of motorsport, radios and desktop programs.
- Texts are in `src/ui/*.js`, `src/core`, `src/app`, `src/linux`, the translations in `src/ui/i18n.js` and `src/app/lang.cpp`. The Russian text is the key of
  the dictionary: change both places, the guides and the self-test, then run `scripts/check_lang.py`. New terms go to the table in
  [DEVELOPMENT.md](DEVELOPMENT.md#terms).
