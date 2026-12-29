# Decisions

**C++ for the plugin and the core, HTML/JS for the interface.** The plugin has to be a native DLL. One C++ core means one build and
one exe without an installer. An interface with a map, charts and tables is faster to make in HTML and looks better than Win32 or ImGui.
C# would need .NET, Electron a hundred megabytes.

**llvm-mingw instead of Visual Studio.** It unpacks into the project folder and needs no installation or administrator rights.

**Timing on every frame.** Earlier the program read the position 20 times a second: at 200 km/h that is an error of up to 3 metres.
Now the plugin passes every frame and the moment of crossing is calculated between them.

**All work on the driver's computer.** Timing at the engineer's side would let the network delay distort the start lights, and a lost
connection would spoil a run. So the engineer controls the driver's program instead of duplicating it.

**Own encryption of the channel instead of TLS.** A common key from the invitation is enough, no certificates are needed.
The primitives are ready-made, from Monocypher, the same on Windows and Linux.

**Map: cities and a backdrop now, roads of the game later.** The road network is inside the game archives and the game is not installed yet.
Until then the map consists of cities measured in the game, driven roads and real geography in the projection of the game.
The projection was checked by cities: the median error is about 500 m.

**Map lines are curves through the measured points.** A curve passes exactly through every point, so the map does not lie.
The canvas has twice the resolution of the screen, otherwise thin slanted lines shimmer.

**Windows instead of panels inside a window.** Two monitors of different proportions are easier to fill with two windows. Each can do everything.

**Updates from Releases, not `git pull`.** The user needs neither git nor a build, and only a checked file gets into a release.

**HUD instead of the game navigator.** The SDK cannot change the navigator route, so the HUD shows the way.

**Only text saves are edited.** The game can write them itself (`g_save_format 2`). This is safer than parsing the binary format.
The experience table comes from the open project TS SE Tool.

**The driver plays without the HUD.** It stays as an option. The realistic way is the voice of the engineer, so the engineer's screen
shows exactly what to say: metres forward, metres aside, degrees.

**Radio without a codec library.** Mu-law at 8 kHz needs 64 kbit/s, nothing beside a video stream, and a real set sounds no better.
It works the same in every browser, so also on Linux.

**The drawn car is about 0.1 s late.** `Glide` in `map.js` draws it between two received positions. Predicting ahead would be faster but shows
places where the car never was. Timing and numbers are not delayed.

**Calm numbers only on the screen.** Averaging recorded data would lose accuracy. Only the shown percentage is filtered, and a real move
passes the filter at once.

**World commands through the game console.** The console is a regular mechanism. Writing the memory depends on the version and may crash the game.

**Undo instead of a question.** Deleted runs are in `trash`, one button brings them back.

**A car setup is a separate mod.** The car mod stays intact, and deleting one file removes the setup.

**Encoded mod files are not decoded.** The author closed them on purpose. Parts that are open can be tuned.

**English first.** The repository is public. Documents, commits and releases are in English, and the program starts in English.
Russian is the second language: the readme, the user guide and the interface. Technical documents have no Russian copies, two copies would drift apart.
