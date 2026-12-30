# Decisions

**C++ for the plugin and the core, HTML/JS for the interface.** The plugin has to be a native DLL. One C++ core means one build and
one exe without an installer. An interface with a map, charts and tables is faster to make in HTML and looks better than Win32 or ImGui.
C# would need .NET, Electron a hundred megabytes.

**llvm-mingw instead of Visual Studio.** It unpacks into the project folder and needs no installation or administrator rights.

**Timing on every frame.** Earlier the program read the position 20 times a second: at 200 km/h that is an error of up to 3 metres.
Now the plugin passes every frame and the moment of crossing is calculated between them.

**All work on the driver's computer.** Timing at the engineer's side would let the network delay distort the start lights, and a lost
connection would spoil a run. So the engineer controls the driver's program instead of duplicating it.

**A race exchanges records, not control.** Every program times its own driver to the frame. The one that holds the race only passes records on, so it can neither spoil
a time nor see the data of another team.

**A team is whoever has its key.** The secret part is encrypted by the sender, so the limit lies where the data leaves the computer, not where it is drawn.

**Own encryption of the channel instead of TLS.** A common key from the invitation is enough, no certificates are needed.
The primitives are ready-made, from Monocypher, the same on Windows and Linux.

**Map: roads from the game files.** The core reads the sectors of all map archives in the background (about 5 s) and keeps the result in a cache.
The engineer gets them from the driver in tiles. Driven roads stay as a trace. Cities come from the same files.
Coasts and borders were real geography until 2026-12-29 and are gone: the game bends the continent its own way, so roads ran through the sea.

**Map mods from the log of the game.** `game.log.txt` lists the mods of the loaded profile with their files and in their order, also those of the Workshop.
The profile knows the same, but it may be stored in a binary form, and the right file of a Workshop mod would have to be guessed. The last list is remembered, because after its start
the game names no mods until a profile is chosen. A mod replaces whole files, as in the game; mods without a map do not cause a new reading.

**One-way roads in Britain.** Roads there carry a flag "traffic on the left" (byte 1, bit 7; 98 % of the roads in Britain, 0.1 % elsewhere), which swaps the direction of the lanes.
Checked by geometry: the opposite carriageway lies on the right of the movement in Britain (12 of 12) and on the left elsewhere (10027 of 10064).

**A ferry costs three times its length, plus boarding.** The shortest way would otherwise always go over the water. The fastest way counts the time of the crossing as the driver
lives it: the clock of the game runs 19 times faster. Speeds of roads are fixed by kind, 130 km/h on a motorway to 50 on a narrow road; only their relation matters.

**Map lines are curves through the measured points.** A curve passes exactly through every point, so the map does not lie.
The canvas has twice the resolution of the screen, otherwise thin slanted lines shimmer.

**Windows instead of panels inside a window.** Two monitors of different proportions are easier to fill with two windows. Each can do everything.

**Updates from Releases, not `git pull`.** The user needs neither git nor a build, and only a checked file gets into a release.

**HUD instead of the game navigator.** The SDK cannot change the navigator route, so the HUD shows the way.

**Only text saves are edited.** The game can write them itself (`g_save_format 2`). This is safer than parsing the binary format.
Game 1.62 encrypts text saves too; the program decrypts them and writes plain text back.
The experience table comes from the open project TS SE Tool.

**The driver plays without the HUD.** It stays as an option. The realistic way is the voice of the engineer, so the engineer's screen
shows exactly what to say: metres forward, metres aside, degrees.

**Radio without a codec library.** Mu-law at 8 kHz needs 64 kbit/s, nothing beside a video stream, and a real set sounds no better.
It works the same in every browser, so also on Linux.

**The FM link of the radio is calculated, not imitated with noise samples.** Voice, carrier, fading, noise and discriminator cost little at 24 kHz,
and hiss, clicks and flutter come out right for every distance and speed without tuning each of them by ear.

**Only live voices.** No synthetic and no pre-recorded phrases in a race. It is the owner's decision for the sake of realism.

**The engineer reads the state, the driver the command.** "1.5 m to the right of the place" for the pit wall, "Move left" for the driver.

**The front axle crosses the lines.** Real light beams see the nose of a car, not its middle, and cars of different length must be timed alike.

**The rolling radius of a tyre is learned while driving.** The files of a car name the radius of an unloaded tyre; with it every wheel would seem to slip a little.

**The browser of the user on Linux.** A window of our own would need GTK and WebKit of the right versions on every distribution. A browser is always there,
and the program stays one static file.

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
