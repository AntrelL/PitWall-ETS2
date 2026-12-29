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
| `demo.set` | `on` | новое состояние |
| `roads.clear` | — | `true` |
| `file.save` / `file.open` | `name`, `text` / — | `true` / текст |
| `dev.*` | — | Только при запуске с `--selftest` |

## События

- `live`, 20 раз в секунду: `connection`, `car`, `state`, `race`, новые точки `roads`, признак `recording`.
- `race`: `type` (`phase`, `gate`, `lap`, `finish`, `warning`, `info`) и `text`.
- `runs`: полный список после нового заезда, `added` — его id.

При подключении через Steam те же сообщения пойдут по сети, см. [STEAM.md](STEAM.md).
