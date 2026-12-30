# Data formats

Data folder: `%LOCALAPPDATA%\PitWall-ETS2`, on Linux `$XDG_DATA_HOME/PitWall-ETS2` (usually `~/.local/share/PitWall-ETS2`); another one is set with `--data <folder>`.

| Path | Contents |
|---|---|
| `config.json` | Game folder, chosen track, HUD, demo, `lang`, `modFolders`, `mapMods` (mods the game had loaded last, all of them), `link` (`listen`, `port`, `key`, `invite`, `tracks`), `screens` (`on`, `port`, `key`, `devices`; `local`: only this computer, for tests), `windows` (layout), `ui` (map layers, quick messages, `drivers`, `role`, `h12` (12-hour clock), `fast` (fastest way instead of the shortest), `volume` 0–1, `radio`: `on, channel, memory, volume, noise, cabin, squelch, distance, roger, scan, prompts, voice, mic, key, keyName`) |
| `garage.json` | Car setups: `cars.<id>.{active, setups[{id, name, values, history}], zones}`, `presets`, `physicsCar` |
| `panels.json` | Panels of this computer, next to `config.json`: `[{id, name, look, w, h, items}]`, see `panels.save` in [API.md](API.md) |
| `races/<id>.json` | Result of a race: `at, track, circuit, laps, own` (own row or -1), `run` (id of the own run), `rows[{place, name, team, teamColor, color, vehicle, finished, total, penalty, gap, best, stops, laps}]`; `total` contains the penalty |
| `team.json` | `teams[{id, name, color, pit, key}]`, `people[{id, name, role, team, color, car}]`, `self` (who drives on this computer), accounts `entries[{id, at, driver, car, kind, sum, note}]` |
| `pit.json` | Pit stop: `rules` and the last `order`, see `pit.save` in [API.md](API.md) |
| `markers.json` | Map markers: `id, name, kind, x, z` |
| `update/` | Downloaded update |
| `tracks/<id>.json` | Track |
| `runs/<id>.json` | Summary of a run, read by the table. The comment is stored here |
| `runs/<id>.full.json` | The same run with lines, route and trace |
| `trash/` | Deleted runs, erased after 30 days |
| `game-roads.bin` | Cache of the roads read from the game files and map mods; made again when they change, may be deleted |
| `roads.bin` | Road map: records `float x, float z, uint32 start`, 12 bytes |
| `demo/` | The same files for the demo mode |
| `webview/`, `WebView2Loader.dll` | Service files of the interface, may be deleted |

Files are written to a temporary one and renamed, so a power failure leaves no half-written file.
A damaged file is skipped and not deleted.

## Track

`id, name, notes, circuit, standingStart, grid, laps, revision, gates, path, points, createdAt, updatedAt`.
Line: `id, name, x, y, z, heading, width, hasHeight`. Route (`path`): `[[x,z],...]`; `points` are the places it was found through, only for editing it further. Lines are stored in driving order.
Grid: `slots, first, spacing, tolerance, poleRight`. Tracks without it get one place 4 m before the line. A run also has `slot`, from 0.

## Trace of a run

`trace` is stored by columns, 20 points a second: `t` (s), `x y z` (m), `h` (heading), `v` (m/s), `rpm`, `thr`, `brk`, `str`,
`fuel` (l), `d` (m from the start), `gear`, `clu` (clutch), `slip` (the worst wheel, −1…1). Runs before 0.4.0 lack the last two.
Crossed lines are in `passes`: `lap, gate, t, segment, speed, missed`. Pit stops are in `stops`: `lap, t, seconds, litres, damage` (per cent repaired), `setup, cost`.

## Shared memory

`Local\PitWallETS2Data`, structures in `src/shared/telemetry_protocol.h`, protocol version 6.
Under Wine it is the file `ets2-pitwall.shm` next to the plugin, see [LINUX.md](LINUX.md#telemetry-from-proton).
Version 5 added gear ratios and final drive, version 6 the place of every wheel (`ahead`, `side`), its `slip` and the learned rolling radius `trim`.

- The snapshot is protected by the counter `seq`: odd means it is being written, the reader tries again.
- Ring buffer of 4096 samples, `ringCount` is how many were written in total.
- **Increase `kProtocolVersion` with every change of the structures.** The program will see another version and ask to update the plugin.
