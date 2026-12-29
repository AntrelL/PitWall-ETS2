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

Reworked and accepted by the owner on 2026-12-29 (0.9.4). Their remark: the voice can be understood almost everywhere until it is gone. Real FM behaves like that,
but the sample had one well known phrase and a clean voice. Judge it in the game with two people. If it is still too clear, let the signal weaken earlier:
the distances are in `Radio.weakness()`, the loss, the slow shadowing and the squelch in `Set.next()` of `radio.js`.

## Devices: one way to connect everything

Asked for by the owner on 2026-12-29. Drivers, engineers, pits of other teams, phones and small screens should all be connected in the same way. The idea of the owner:
connecting and the role are two things. First two devices get to know each other, then each one says what it is, and that can change at any moment. The
details below are a proposal.

**1. Connecting, the same for everything.** One side adds a new device (invitation, QR code or, later, a Steam friend), the other side accepts it. From then on both have
each other in the list "Devices" under a name, and connect again by themselves. A device can be renamed, blocked or removed.

**2. The role, chosen on the device itself.** It is announced to everybody connected and the picture on their side changes at once, without connecting again:

| Role | How others see it | What can be done with it |
|---|---|---|
| Driver | Car on the map, telemetry, readiness | Messages, radio, start, guiding, setups |
| Engineer (pits) | Member of the pit wall | Radio, common log, sharing of tracks and setups |
| Race control | Holder of the race | Joining a race, public table |
| Screen | Name, size, chosen layout | Choosing and editing its layout |
| None | Connected, waiting | Only the name and the state |

**3. The relation, own team or rival.** It is not part of the role: the same driver is one's own for one pit wall and a rival for another. Both sides have to agree to be one team.

What can be done with a device follows from role and relation, so the interface asks one table instead of having a special case for each kind:
a card in the list shows the state, the role and only the actions that are possible now. New kinds of devices are a new line in that table.

Rules:

- **A role is a statement, not a permission.** The side that owns the data decides what it sends and accepts, as `allowedRemotely()` does today. A device that calls itself an engineer gets
  nothing until it is accepted as one of the own team; for that a new role with more rights asks for a confirmation once.
- Changing the role takes effect at once: what is no longer allowed stops being sent, open sections close with a short notice.
- During a run a driver cannot stop being the driver by accident: the change asks first and ends the run.
- One device may have several connections at once, for example an engineer with two drivers and a phone. Today `Link` knows one driver, and the choice of engineer or driver is
  mixed with the way of connecting.
- The way of the data (IP, browser, Steam) stays below this, in `Channel`. The list looks the same for all of them.
- A phone in a browser is a device like the others, but can only be a screen.

Steps: a list of devices with a stable id and key for each, instead of one common key; role and its changes as a message of `Link`; the table of
actions; several connections at once; then screens, teams and race control as roles on top. Old invitations have to keep working or be replaced with a clear message.

Used by: [extra screens](#extra-screens-phones-tablets-small-displays), [several drivers](#several-drivers), [teams](#teams-and-what-a-rival-may-see), [race events](#race-events), [Steam](STEAM.md).

## Extra screens: phones, tablets, small displays

**Panels** (idea of the owner, 2026-12-29). A panel is a template: a size and widgets placed freely, each a number, a bar or a round dial. It is made once
in the editor and shown anywhere: as a window of any size on this computer, or on a phone or tablet. One code draws it everywhere (`src/ui/panel.js`).
Done in 0.10.0: editor, windows, phones. Left: more instruments (map, flags, start guide, radio, wheels), colours and themes, a window always on top or without a frame.

The driver puts a phone behind the wheel and sees a dashboard; the engineer may use any spare screen the same way.

Done in 0.10.0: page in the browser, QR code or typed address, list of devices with their size, six ready layouts, two with round dials, read-only (`src/app/screens.cpp`, `src/ui/phone.html`).
It sends the values about 20 times a second as server-sent events. Left: every frame of the game, measuring the delay, the Android app.

- A screen is one of the roles of a [device](#devices-one-way-to-connect-everything) and is added like any other.
- A device opens an address of the driver's (or engineer's) program in its browser, nothing is installed. A QR code with the address and
  a key is shown in the program. This is the same local server Linux needs, so it comes together with it.
- The list of devices: name, resolution and orientation, taken from the device itself or typed in. Each has its own layout.
- Layout editor in the program: a frame with the proportions of the device and widgets that snap to a grid and to each other: revs with the
  zones of the car, gear, speed, lap time and gap, flags, fuel, temperatures, damage, start guide, map, radio state. Asked for by the owner on 2026-12-29: revs, speed, fuel and temperatures can each be a number, a bar or a round dial
  with a needle, so that a complete dashboard of a real car can be put together, with its warning lamps (lights, hazard, handbrake, oil, battery).
- The device shows only the layout, full screen, and cannot control anything.
- Low delay: a separate small binary message with the values the layout needs, sent with every frame of the game instead of the 20 per second
  of `live`; over WebSocket with TCP_NODELAY in the local network. The device draws the newest value at once, without the smoothing of maps.
  Goal: under 50 ms from the game to the screen, to be measured.
- Android app (APK), after the browser version: a thin shell around the same page. It finds PitWall in the local network, keeps the screen on,
  hides the system bars and starts the last layout by itself. Updates from the GitHub releases like the main program; Android asks the
  user to confirm each installation. Needs a signing key that is kept outside the repository: without the same key updates are refused.

## Several drivers

Done for 0.12.0: teams, a race that others join, the table of places, the limit between teams ([REMOTE.md](REMOTE.md#race-of-several-drivers)). Common lights and matched clocks are done too. Left from the text below: merging of team settings, radio channels with a team key, one engineer with two drivers in full.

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
- Done for 0.12.0: place with a radius, fuel by litres or laps, repair, setup, calculated time in the run, costs in the journal ([rules](RACE-RULES.md#pit-stop)). Not done: the pump by the engine being off, recovery, own garages, charging the money inside the game.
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

Done in 0.10.0: presets with parts, history of a setup, the journal of money with totals (`src/core/team.cpp`), the same in `car.exe` except the journal.
Left: a list of drivers with their cars, several cars of one model, entries made by the game (the SDK reports fines and refuelling), money and experience over the link.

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

Done in 0.10.0 for driven roads (`src/core/road_graph.cpp`): search, dragging and adding points, guiding the driver along the way and finding it again.
Left: the roads of the game files, directions and ferries, "fastest", crossings that are really bridges, spoken directions. The original plan:

- **Road graph.** Two sources behind one interface: the roads already driven (`RoadMap`, available now) and the network from the game files
  (`base_map.scs`, DLC, map mods; needs the game). Directions, lanes and ferries come only from the second one.
- **Search.** A* between neighbouring points; the points can be dragged, added in the middle and removed, the way is recalculated at once.
  "Shortest" and "fastest". Where there is no road the piece is a straight line and is marked as such.
- **For a track.** Points → way → start and finish → "Split into sectors" (exists already) → manual corrections of the lines.
- **For guiding.** The same way can be sent to the driver without making a track: the arrow, the distance and the voice ("in 300 m left").
  The engineer can change it during the drive. Leaving the way recalculates it here, but never in a race, where the route is fixed.
- Coordinates: a point can also be entered as `x; z`, and copied from any place on the map.

## Race events

Done for 0.12.0: common start, places on the grid, positions and gaps, penalties for a false start, results. Left: replay with all cars, saved setups of a race, starting order by results.

Asked for by the owner on 2026-12-29. Needs several drivers on the link and the team accounting.

- **Setup**: solo or several drivers, [one team or several](#teams-and-what-a-rival-may-see), track, laps, kind of start, places on the grid, a car for every driver. A setup can be saved and used again.
- **During the race**: positions, gap to the leader and to the car ahead, laps left, best lap and sectors of each driver.
- **Result**: final places, total time, gaps, best laps, penalties and retirements; kept in the archive.
- **Replay**: all cars on one map and one time axis, the data of any chosen driver, and the camera recording of each of them (see the synchronous
  video); of another team only what it allows. The clocks of the PCs differ, so every recording and trace is placed on the common time of the race.

## Steering wheel and pedals

Asked for by the owner on 2026-12-29, not a priority. Every car should have its own force of the wheel, its own pedal curves and so on, and the driver or the
engineer should be able to set them in PitWall. Support for every wheel is not a goal: both the owner and the driver have a **PXN V10 Pro** (direct drive).

There are two places with settings, and both matter:

- **The game**: force feedback, sensitivity, dead zones and the like. To find out: which files of the profile keep them in 1.62.4.2, whether the
  game reads them again without a restart and whether some can be changed through the console.
- **The PXN application**: rotation angle, total force, damping, pedal curves. To find out: where it keeps its profiles, whether it can import one or be told to
  switch, and what works on the driver's Linux computer. Writing to the wheel directly comes last and only if the way is documented: a wrong command to a direct drive is dangerous.

What it could look like:

- A wheel profile belongs to a car, next to its setup in the garage, and is copied and compared like a setup. Names of the fields say where each one lives.
- The engineer edits it over the link, the driver's program applies it. The driver sees what was changed and can take it back.
- Never during a run or while the car moves: a sudden change of force can hurt the hands. Limits for the force are set by the driver.
- If a value cannot be written, PitWall shows it as a note to set by hand, so a profile is still useful.
- Pedal curves could also be drawn from the telemetry: the position of the pedal against what the game receives.
