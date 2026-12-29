# Data formats

Data folder: `%LOCALAPPDATA%\PitWall-ETS2`, another one is set with `--data <folder>`.

| Path | Contents |
|---|---|
| `config.json` | Game folder, chosen track, HUD, demo, `lang`, `modFolders`, `link` (`listen`, `port`, `key`, `invite`, `tracks`), `windows` (layout), `ui` (map layers, quick messages, wheel sizes) |
| `garage.json` | Car setups: `cars.<id>.{active, setups[{id, name, values}], zones}`, `physicsCar` |
| `markers.json` | Map markers: `id, name, kind, x, z` |
| `update/` | Downloaded update |
| `tracks/<id>.json` | Track |
| `runs/<id>.json` | Summary of a run, read by the table. The comment is stored here |
| `runs/<id>.full.json` | The same run with lines, route and trace |
| `trash/` | Deleted runs, erased after 30 days |
| `roads.bin` | Road map: records `float x, float z, uint32 start`, 12 bytes |
| `demo/` | The same files for the demo mode |
| `webview/`, `WebView2Loader.dll` | Service files of the interface, may be deleted |

Files are written to a temporary one and renamed, so a power failure leaves no half-written file.
A damaged file is skipped and not deleted.

## Track

`id, name, notes, circuit, standingStart, grid, laps, revision, gates, path, createdAt, updatedAt`.
Line: `id, name, x, y, z, heading, width, hasHeight`. Route: `[[x,z],...]`. Lines are stored in driving order.
Grid: `slots, first, spacing, tolerance, poleRight`. Tracks without it get one place 4 m before the line. A run also has `slot`, from 0.

## Trace of a run

`trace` is stored by columns, 20 points a second: `t` (s), `x y z` (m), `h` (heading), `v` (m/s), `rpm`, `thr`, `brk`, `str`,
`fuel` (l), `d` (m from the start), `gear`, `clu` (clutch), `slip` (the worst wheel, −1…1). Runs before 0.4.0 lack the last two.
Crossed lines are in `passes`: `lap, gate, t, segment, speed, missed`.

## Shared memory

`Local\PitWallETS2Data`, structures in `src/shared/telemetry_protocol.h`, protocol version 5 (gear ratios and final drive added).

- The snapshot is protected by the counter `seq`: odd means it is being written, the reader tries again.
- Ring buffer of 4096 samples, `ringCount` is how many were written in total.
- **Increase `kProtocolVersion` with every change of the structures.** The program will see another version and ask to update the plugin.
