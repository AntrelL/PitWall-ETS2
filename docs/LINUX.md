# Linux

One file, `PitWall-ETS2-linux`: a static program for any x86-64 distribution. The game is the Windows one, run by Proton or Wine.

## How it differs from Windows

| Part | Windows | Linux |
|---|---|---|
| Interface | WebView2 inside the program | the user's browser, a window without tabs and address bar |
| Wire between page and program | `chrome.webview` messages | WebSocket to `127.0.0.1` (`src/linux/server.cpp`, `wire` in `src/ui/base.js`) |
| Telemetry | named shared memory | a file both sides map |
| Talk button | `GetAsyncKeyState`, `joyGetPosEx` | X11 key map, `/dev/input/js*` (`src/linux/input.cpp`) |
| Sound of the game | process loopback | `pactl` and `parec` (`src/linux/sound_capture.cpp`) |
| Dialogs | system | `zenity` or `kdialog` |
| Update | WinHTTP, BCrypt | `curl`, `sha256sum` |
| Text | Segoe UI, Bahnschrift | Open Sans under their names, built in |
| Data | `%LOCALAPPDATA%\PitWall-ETS2` | `$XDG_DATA_HOME/PitWall-ETS2`, usually `~/.local/share/PitWall-ETS2` |
| HUD, typing into the console, window placement | yes | no |

Everything in `src/core`, `src/ui` and most of `src/app` is shared. Files of `src/linux` replace those of `src/app` with the same name.

## Interface in the browser

- The default browser comes first. Zen, Firefox, LibreWolf, Floorp and Waterfox, then the Chromium family, also from Flatpak or as an AppImage
  that has a `.desktop` file. Otherwise `xdg-open` shows an ordinary tab.
- The browser gets a profile of its own in the data folder. Nothing is shared with the user's browsing; `userChrome.css` hides the tabs.
  Flatpak browsers keep that profile in `~/.var/app/<id>/pitwall`.
- `http://127.0.0.1` counts as a secure page, so the microphone and the audio thread work.
- The server listens on this computer only. Each start makes a new random key; a request without it, with a foreign `Host` or `Origin` is refused.
- There is one main window, because it owns the radio. A new one replaces it. The program ends 5 seconds after the last window is closed.
- A second start opens a window of the running copy: `lock` and `address` in the data folder.

## Telemetry from Proton

Memory of a program in Wine cannot be seen from outside. The plugin finds out that it runs in Wine (`wine_get_version`) and maps the file
`ets2-pitwall.shm` next to itself, or `/dev/shm/ets2-pitwall` when the folder is read-only. The program maps the same file.
The clocks of the two systems differ, so the game counts as gone when the block has not changed for 5 seconds.

## Folders

The game is looked for in all Steam libraries, including Flatpak and Snap. Documents are inside a prefix: `compatdata/*/pfx`, Lutris, Heroic,
Bottles and `~/.wine` are searched, and the one with the newest `config.cfg` wins. `PITWALL_GAME_DOCUMENTS` sets the folder by hand.

## Talk button under Wayland

Programs are not allowed to read keys there. XWayland still answers while an X11 window has the focus, and the game under Proton is one.
In other windows use the button in the program, or a wheel button, which always works.

## Computer voice

Off by default. The browser takes voices from speech-dispatcher (`speech-dispatcher`, `espeak-ng`). Without them only the signals are heard, and the radio page says so.

## Build

`scripts/build-linux.ps1` on Windows after `build.ps1`; Zig from `.tools` compiles for `x86_64-linux-musl`. `scripts/release.ps1` publishes both files.

## Checked

In WSL Ubuntu: core and link tests; the self-test in Zen; the radio in Firefox; the real plugin in Wine 12 with a program that drives it
(`plugin-tests.exe <dll> --drive <seconds>`), including a killed game. Not checked: the game itself, Steam's container, Flatpak, a wheel, a real microphone.
