# API between the interface and the core

Transport: WebView2 messages, on Linux a WebSocket, JSON. Implementation: `App::call` in `src/app/app.cpp`, client: `rpc()` in `src/ui/base.js`.

Request: `{"id":1,"method":"tracks.select","params":{"id":"..."}}`
Answer: `{"id":1,"result":...}` or `{"id":1,"error":"text for the user"}`
Event: `{"event":"live","data":{...}}`

Error texts are Russian in the code; the interface translates them when it shows them.

## Methods

| Method | Parameters | Answer |
|---|---|---|
| `state` | — | The whole state: tracks, runs, roads, game, version, link |
| `tracks.save` | `track` | `id`, `tracks`. An empty `id` creates a track |
| `tracks.delete` / `tracks.select` | `id` | list of tracks / `true` |
| `record.start` / `record.stop` | — | `true` / points `[[x,z],...]` |
| `race.arm` / `race.stop` | — | `true` |
| `race.autoRearm` | `on` | `true` |
| `radio.send` | `type` (`start`, `voice`, `end`), `talk`, `mhz`, `data`, `roger` | `true`. The event `radio` goes to everybody else, see [RADIO.md](RADIO.md) |
| `ui.talk` | `on` | `true`. While on, the window gets the sound of the game as the event `cabin` |
| `ui.learn` | `on` | `true`. The next pressed button comes as the event `ptt`: `learned`, `name` |
| `race.slot` | `slot`, from 0 | `tracks`. Place on the grid, not during a run |
| `race.reference` | `id`, empty = the best | `true` |
| `runs.get` | `id` | The whole run with its trace |
| `runs.delete` / `runs.restore` | `ids` | `runs`, `tracks`, and `failed` after deleting |
| `runs.comment` | `id`, `text` | `true` |
| `pit.hud` | `on` | `true` |
| `pit.message` | `text`, `seconds`, `from`: `engineer` or `driver` | `true`; a line in the common log, from the engineer also on the HUD |
| `pit.target` | `x`, `z`, `name`, `fast`: least time instead of least distance; nothing = cancel | `true` |
| `game.state` | — | Folder, plugin, console, save format |
| `game.timing` | — | `frames`, `frameMs`, `errorMs`, `longestGapMs`: accuracy measured in the game |
| `game.browse` / `game.detect` | — | path |
| `game.setPath` | `path` | state of the game |
| `game.installPlugin` / `game.removePlugin` | — | state of the game |
| `game.configure` | `console`, `textSaves` | state of the game |
| `game.command` | `commands` | `true`. Only known variables with numbers |
| `saves.list` | — | `running`, `profiles` |
| `saves.levelXp` | `level` | experience for the level |
| `saves.apply` | `path`, `money`, `level` | profiles |
| `garage.state` / `garage.scan` | — | Cars, limits of fields, folders, setups, state of the mod. `scan` reads the files again |
| `garage.addFolder` / `garage.removeFolder` | — / `path` | the same |
| `garage.save` | `car`, `active`, `setups`, `zones` (three numbers or nothing) | the same. All setups of one car |
| `garage.preset.save` | `car`, `setup` (id), `name` | the same |
| `garage.preset.apply` | `id`, `car`, `parts` | the same and `missing`: what the car cannot take, as `part.key` |
| `garage.preset.delete` | `id` | the same |
| `room.host` | `mode`: `pc`, `net`; `newKey` | `mode, ready, error, others, invites, invite`. Also `state.room` and the event `room` |
| `room.gather` / `room.start` / `room.finish` | — | only where the race is held: gather for a common start on the selected track, start those who are ready, end or cancel |
| `room.races` / `room.forget` | — / `id` | results, the newest first. Also `state.races` and the event `races` |
| `room.join` / `room.leave` | `invite` / — | the same |
| `team.save` | any of `teams`: `id, name, color, pit, key`; `people`: `id, name, role, team, color, car`; `self`; `entries`: `id, at, driver, car, kind, sum, note` | `entries`, `totals`. Below zero is an expense; `kind`: `purchase`, `repair`, `tuning`, `fuel`, `fine`, `prize`, `other` |
| `pit.save` | `rules` (`radius, base, pump, repairTime, setupTime, fuelPrice, repairPrice, setupPrice`), `order` (`fuel`: `none`, `full`, `litres`, `laps`; `amount, repair, install, car, setup`); either may be left out | `rules`, `order`. Also `state.pit` |
| `pit.call` | `on` | `true`. Calls the driver in; the work begins when the car stands in the box |
| `pit.begin` / `pit.cancel` | — | `true` |
| `pit.latest` | — | `true`. The newest save is used even if it is older than the beginning of the work |
| `garage.install` | `car` | the same. Builds `pitwall_setup.scs`, an empty one when there are no setups |
| `markers.save` | `markers`: `id, name, kind, x, z`; kind is empty, `pit`, `fuel`, `service` or `danger` | `true` |
| `ui.set` | `layers` (names in `MapLayers` of `map.js`), `phrases`, `wheels`, `calm`, `drivers` (`name, color`), `role`, `radio`, `volume` | `true`. Added to the stored fields |
| `lang.set` | `lang`: `en` or `ru` | `true`, event `lang` to every window |
| `link.listen` | `mode`: `off`, `pc`, `net`; `newKey` | `remote`, `listen`, `invites`, `engineers`, `error`. Disconnects from a driver |
| `link.connect` | `invite` | `remote`, `ready`, `delay`, `invite`, `error` |
| `screens.set` | `on`, `newKey` | phones: `on`, `addresses`, `devices[{id, name, w, h, layout, online}]`. Also `state.screens` |
| `panels.save` | `panels[{id, name, w, h, look, items[{t, s, x, y, w, h}]}]`, all of them; `look`: `modern`, `classic`; places in cells of a 24 × 24 grid | `true`. Also `state.panels`, event `panels`. Kinds and styles: `Panels.Kinds` in `panel.js` |
| `driver.panels` | — | panels and devices of the driver, for the engineer: `panels`, `screens` without `addresses`. Event `driverPanels` |
| `driver.panels.save` / `driver.screens.layout` | as `panels.save` / `screens.layout` | done on the driver's computer |
| `screens.layout` | `id`, `layout`: `race`, `dials`, `classic`, `revs`, `times`, `car` or the id of a panel | the same |
| `screens.forget` | `id` | the same |
| `link.test` | — | the same, starts an engineer window on this computer |
| `library` / `tracks.put` | — / `track` | Internal: the engineer's copy of the library |
| `update.check` / `update.install` | — | state; progress comes with the event `update` |
| `window.page` | `page`, `title` | `true`. A window tells what it shows |
| `window.open` | `page` | id of the window |
| `window.arrange` | `page` for the second monitor | `true` |
| `window.fullscreen` / `window.close` | — | `true` or `false` |
| `window.list` | — | `windows`, `monitors` |
| `demo.set` | `on` | the new state |
| `map.tiles` | `tiles`: `[[x,z],...]`, up to 64 | `tiles`: `[[x,z,base64],...]`, int16 records of 9 numbers, see `GameGraph::packTile` |
| `map.overview` | — | `data`: base64, int16 `ax,az,bx,bz` in units of 4 m |
| `roads.clear` | — | `true` |
| `roads.route` | `points`: `[[x,z],...]`, `closed`, `fast` | `legs`: `path`, `length`, `onRoad`, `ferry` for every piece between two points |
| `file.save` / `file.open` | `name`, `text` / — | `true` / text |
| `dev.*` | — | Only with `--selftest` |

## Events

- `live`, 20 times a second: `connection`, `car`, `state`, `race`, new points `roads`, the flag `recording`.
  `state.revZones` is where green, yellow and red begin; `race.staging` has `forward`, `side`, `headingError` relative to the place `x`, `z`,
  and `hint`, the instruction for the driver. The engineer's words are made in `race.js`. `race.countdown` has the seconds to the first light and to the start.
- `live.event`: the common start: `id, state` (`gather`, `start`, `race`, `done`), `slot` (-1: no place), `track`, `joined`, `host`, `problem`.
- `live.room`: only in a race, everybody sorted by place: `id, own, name, team, teamColor, color, vehicle, live, car` (`[t, x, z, heading, speed]`), `track`, `run`, `place` (0: another track or not racing), `gap`, `interval`, `laps`, and `mate` for the own team.
- `live.pit`: `phase` (`idle`, `called`, `save`, `load`), `box` (`name`, `distance`), `inBox`, `stopped`, `plan` (`litres, damage, seconds, cost, unknownLap`), `perLap`, `error`, `save`. `live.race.held`: the clock stands.
- `race`: `type` (`phase`, `gate`, `lap`, `finish`, `warning`, `info`, `pit`) and `text`.
- `cabin`: `works` when the capture of the sound of the game begins or ends (`gameSound` in `state`), or `sound`: 16-bit samples, 8 kHz, one channel, base64. Never sent to the engineer.
- `radio`: a message of `radio.send` from another side with `from`. `ptt`: `down`, or `learned` and `name` after `ui.learn`.
- `lang`: the language was changed.
- `world`: `status` (`none`, `reading`, `ready`, `failed`), `roads`, `tile`, `cities`: `[[name, country, x, z, 1],...]`: roads and cities of the game; `ferries`: `[ax, az, bx, bz, ...]`, `mods`: names of the map mods in use; also in `state`.
- `guide`: `path`, the way to the chosen point along known roads; empty when it is unknown. `live.target.left` is the distance along it, `live.target.ferry`: a part of it is on board.
- `runs`: the full list after a new run, `added` is its id.
- `sync`: what another window has changed, `from` is its id. `reload`, `roadsCleared`: another library, erased map.
- `update`: `status` (`idle`, `checking`, `upToDate`, `available`, `downloading`, `ready`, `failed`), `version`, `notes`, `error`.
- `screens`: phones connected to this computer, fields as in the answer of `screens.set`.
- `link`: state of the connection between driver and engineer, fields as in the answer of `link.*`.
- `notice`: `text`, a message for the user.

With two computers the same messages travel over the network, see [REMOTE.md](REMOTE.md).
