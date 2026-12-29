# Detailed plans

What the owner has asked for and how to do it. Order and status: [ROADMAP.md](ROADMAP.md).

## Linux

The driver plays on Linux. The program must work on both Windows and Linux.

Portable already: `src/core`, the interface, `channel.cpp`, `link.cpp`. Tied to Windows: `main.cpp` (windows, WebView2), `hud.cpp`
(GDI+), `game.cpp` (registry, keyboard), `telemetry_source.cpp` (shared memory), `updater.cpp` (WinHTTP).

1. Interface in a browser: the program serves the page on `127.0.0.1` and talks over WebSocket. This replaces WebView2.
   Requests to the local server must need a random key in the address, otherwise any web site could call it.
2. HUD: a transparent X11 window that lets clicks through. Under Wayland games usually run through XWayland.
3. Plugin: a `.so` with POSIX memory for the native game; the present DLL for the game under Proton or Wine.
   Memory of a Windows process inside Wine is not visible to a Linux program, so the DLL has to map a file both sides can see.
4. Updates: a separate release file for each system.
5. Testing: the development computer has WSL with Ubuntu 26.04 and graphics. It has no compiler yet.

To find out: does the driver have the native Linux game or the Windows version through Proton/Wine?

## Radio

Done for Windows in 0.8.0: [RADIO.md](RADIO.md). Left:

- Linux: the talk button through `/dev/input` (`src/app/input.cpp`). The voice itself is in the browser part and needs no changes.
- Spoken prompts for the pit box, as for the place on the grid.
- With several drivers: a channel for each of them and one for all.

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

## Pit stop

The pit box is entered with the same drawing as the place on the grid: `drawBox()` in `race.js` needs only a place and a heading.

- A pit stop is placed on the map and has a radius. The car is in the pit when it stands inside the circle.
- Repair, refuelling and installing a setup are allowed only there. For a setup the last position of the car counts, because the game
  is closed while installing.
- The pit box is entered with the same view from above as the start place: `drawBox()` in `race.js` needs only a place and a heading.
- "Recovery" brings the car back to the pit at any moment. The run then ends as not finished and the log keeps the event.
- Without a pit stop on the map there are no limits.
- The SDK only reads, so repair and moving the car need another way. Try in the game, in this order: the developer console (`goto` and
  moving the truck to the free camera), editing the save (`truck_placement`, wear fields) with a quick load, writing the memory.
- The time in the pit and the list of work go into the run.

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
