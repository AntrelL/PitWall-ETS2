# API между интерфейсом и ядром

Транспорт — сообщения WebView2, JSON. Реализация: `App::call` в `src/app/app.cpp`, клиент `rpc()` в `src/ui/base.js`.

Запрос: `{"id":1,"method":"tracks.select","params":{"id":"..."}}`
Ответ: `{"id":1,"result":...}` или `{"id":1,"error":"текст для пользователя"}`
Событие: `{"event":"live","data":{...}}`

## Методы

| Метод | Параметры | Ответ |
|---|---|---|
| `state` | — | Всё состояние: трассы, заезды, дороги, игра, версия |
| `tracks.save` | `track` | `id`, `tracks`. Пустой `id` создаёт трассу |
| `tracks.delete` / `tracks.select` | `id` | список трасс / `true` |
| `record.start` / `record.stop` | — | `true` / точки `[[x,z],...]` |
| `race.arm` / `race.stop` | — | `true` |
| `race.autoRearm` | `on` | `true` |
| `race.reference` | `id`, пусто — лучший | `true` |
| `runs.get` | `id` | Заезд целиком, с записью |
| `runs.delete` / `runs.restore` | `ids` | `runs`, `tracks`, при удалении `failed` |
| `runs.comment` | `id`, `text` | `true` |
| `pit.hud` | `on` | `true` |
| `pit.message` | `text`, `seconds` | `true` |
| `game.state` | — | Папка, плагин, консоль, формат сохранений |
| `game.browse` / `game.detect` | — | путь |
| `game.setPath` | `path` | состояние игры |
| `game.installPlugin` / `game.removePlugin` | — | состояние игры |
| `game.configure` | `console`, `textSaves` | состояние игры |
| `game.command` | `commands` | `true`. Только разрешённые переменные с числами |
| `saves.list` | — | `running`, `profiles` |
| `saves.levelXp` | `level` | опыт для уровня |
| `saves.apply` | `path`, `money`, `level` | профили |
| `pit.target` | `x`, `z`, `name`, пусто — отменить | `true` |
| `markers.save` | `markers`: `id, name, x, z` | `true` |
| `ui.set` | `layers`, `phrases`, `wheels` | `true`. Поля дополняют сохранённые |
| `update.check` / `update.install` | — | состояние / оно же, ход виден в событии `update` |
| `window.page` | `page`, `title` | `true`. Окно сообщает, что в нём открыто |
| `window.open` | `page` | id окна |
| `window.arrange` | `page` для второго монитора | `true` |
| `window.fullscreen` / `window.close` | — | `true` или `false` |
| `window.list` | — | `windows`, `monitors` |
| `garage.state` / `garage.scan` | — | Машины, пределы полей, папки, настройки, состояние мода. `scan` перечитывает файлы |
| `garage.addFolder` / `garage.removeFolder` | — / `path` | то же |
| `garage.save` | `car`, `active`, `setups` | то же. Все настройки одной машины |
| `garage.install` | `car` | то же. Собирает `pitwall_setup.scs` |
| `lang.set` | `lang`: `ru` или `en` | `true`, событие `lang` всем окнам |
| `link.listen` | `mode`: `off`, `pc`, `net`; `newKey` | `remote`, `listen`, `invites`, `engineers`, `error`. Отключает от гонщика |
| `link.connect` | `invite` | `remote`, `ready`, `delay`, `invite`, `error` |
| `link.test` | — | то же, запускает окно инженера на этом компьютере |
| `library` / `tracks.put` | — / `track` | Служебные: копия библиотеки у инженера |
| `demo.set` | `on` | новое состояние |
| `roads.clear` | — | `true` |
| `file.save` / `file.open` | `name`, `text` / — | `true` / текст |
| `dev.*` | — | Только при запуске с `--selftest` |

## События

- `live`, 20 раз в секунду: `connection`, `car`, `state`, `race`, новые точки `roads`, признак `recording`.
- `race`: `type` (`phase`, `gate`, `lap`, `finish`, `warning`, `info`) и `text`.
- `sync`: что изменило другое окно, `from` — его id. `reload`, `roadsCleared` — сменилась библиотека, стёрта карта.
- `update`: `status` (`idle`, `checking`, `upToDate`, `available`, `downloading`, `ready`, `failed`), `version`, `notes`, `error`.
- `notice`: `text`, сообщение пользователю.
- `runs`: полный список после нового заезда, `added` — его id.

- `link`: состояние связи гонщика и инженера, поля как в ответе `link.*`.

При работе на двух компьютерах те же сообщения идут по сети, см. [REMOTE.md](REMOTE.md).
