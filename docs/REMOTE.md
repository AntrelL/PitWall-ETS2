# Driver and engineer on different computers

Both run PitWall of **the same version**. The driver's computer does all the work: reads the game, takes time, draws the HUD,
stores tracks and runs. The engineer's program shows the same sections and sends its requests there.
So the network delay does not affect times and start lights, and a lost connection does not abort a run.

## How to connect

1. Driver: Settings → "Access for the engineer" → "Over the network". Answer "Allow" when Windows asks about network access.
2. The driver copies the invitation with the right address and sends it to the engineer: `192.168.0.5:47800 ABCD-EFGH-JKLM`.
3. The engineer pastes it under "I am the engineer" → "Connect". Next time the program connects by itself.

To try it on one computer press "Open the engineer window on this computer". Access is then open to this computer only.

If the engineer is in another network there are two ways: forward TCP port 47800 on the driver's router and use the external address,
or join the computers with a VPN. Later Steam will replace this: [STEAM.md](STEAM.md).

Planned: one list of devices for drivers, pits, screens and other teams, see [PLANS.md](PLANS.md#devices-one-way-to-connect-everything).

## What the engineer can do

Tracks, runs, start and stop, messages, guidance, car setups, time and weather in the game.
Only the driver: game folder, plugin, `config.cfg`, saves (money and level), mod folders, demo mode.
The list is `allowedRemotely()` in `src/app/app.cpp`. **A new API method is refused remotely until it is added there.**

## The engineer's copy of the library

After connecting and after every change the engineer's program asks for `library` and copies what is missing.

- Runs are copied from the driver one by one, the newest first. Deleting by the engineer removes both copies. Deleting by the driver
  leaves the engineer's copy.
- Tracks can be edited without a connection too. For each one `updatedAt` of the last match is kept (`config.json` → `link.tracks`),
  which shows who has changed the track. Changed by one side: that version wins. Changed by both: the engineer's version is kept
  next to the other one, marked "(2)".
- Markers are taken from the driver. Demo data is not copied.

## Race of several drivers

A second, separate connection (`src/app/room.cpp`, port 47802, `config.json` → `room`): one program holds the race, the programs of the other drivers join it. It only
exchanges records ten times a second. The host can only gather the drivers for a common start; a guest who is driving a run or recording a route is left alone. Engineers stay connected to their driver and get the table in the driver's `live` event.

- **Public record**: name, team, car, place on the map, track, state and times of the run. `checkedPublic()` builds it and also filters what comes in, so a changed program
  can neither leak more by accident nor send rubbish to the interface.
- **Sealed part**: pedals, revs, fuel, damage, temperatures; XChaCha20-Poly1305 with a key made of the team key. A program that opens it is a team mate, there is no list of teams to trust.
- Places and gaps are calculated by every program for itself (`standings()` in `src/core/standings.cpp`), only among cars on a track with the same lines (`trackPrint()`).
- **Common start** (`RaceEvent` in `src/core/race_event.cpp`, `src/app/event.cpp`): the host sends the track and the places, waits until all are ready and orders the lights 1.5 s ahead
  by its own clock. Guests know the difference of the clocks from ping answers, the quickest one of the last half a minute counts. An error of this difference shifts only what is seen:
  each run is timed from its own lights.
- A lost connection does not end a race: the guest comes back with the same id. After 30 s of silence it is retired. The host closing the program ends the race without a result.
- A received track is checked, saved under a new id and never replaces an own one.
- Not done: replay with all cars, starting order by results.

## Inside

| Layer | File | Task |
|---|---|---|
| `Channel` | `src/app/channel.h` | Delivers whole messages in order. TCP now, Steam will be the second implementation |
| `Link` | `src/app/link.h` | Roles, greeting, requests of windows, events, reconnecting every 2 s |
| `App` | `src/app/app.cpp` | Permissions, own data in the answer to `state`, copy of the library |

- The engineer's windows get the numbers `1000·n + window` at the driver's side, so requests and `sync` events work as with ordinary windows.
- Each side sends a greeting: the mark `PTWLINK1` and 32 random bytes. The key and both greetings give two session keys
  (BLAKE2b), one for each direction.
- A frame is its length (4 bytes), ciphertext and a 16-byte tag. XChaCha20-Poly1305 with the frame number as the nonce, so a frame
  cannot be forged, repeated or reordered. A wrong key shows on the first frame.
- Messages are split into parts of 16 KB. Traces of runs (`bulk`) give way to the rest, so a download does not delay telemetry.
  On a slow line `live` frames are skipped, except the ones with new roads.
- 15 s of silence is a lost connection. A queue over 64 MB closes the connection.
- The channel is written for Windows and Linux (POSIX sockets, Monocypher), and its tests pass on both.

Checks: `tests/link_tests.cpp` (keys, rubbish, large messages, a lost connection); the parts `link` and `library` of
`scripts\selftest.ps1` start real copies of the driver and the engineer.
