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

## Pit stop

- A pit stop is placed on the map and has a radius. The car is in the pit when it stands inside the circle.
- Repair, refuelling and installing a setup are allowed only there. For a setup the last position of the car counts, because the game
  is closed while installing.
- "Recovery" brings the car back to the pit at any moment. The run then ends as not finished and the log keeps the event.
- Without a pit stop on the map there are no limits.
- The SDK only reads, so repair and moving the car need another way. Try in the game, in this order: the developer console (`goto` and
  moving the truck to the free camera), editing the save (`truck_placement`, wear fields) with a quick load, writing the memory.
- The time in the pit and the list of work go into the run.

## Weather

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
