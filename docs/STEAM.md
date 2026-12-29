# Connection over Steam: plan

Status: **not started**. The connection by IP works ([REMOTE.md](REMOTE.md)), Steam will be a second implementation of `Channel`.
AppID 480 is used during development.

## How it will work

1. The driver presses "Create session": the program opens a Steam lobby (`ISteamMatchmaking`).
2. The driver invites the engineer through Steam friends. This replaces the address and the key.
3. Data goes through `ISteamNetworkingSockets` (P2P). Steam gets through NAT by itself and nobody sees the IP.

Permissions, versions, splitting into parts and priority of live data are already solved in `Link` and `Channel`.

## What is needed

- The Steamworks SDK: downloaded from the Steamworks site after signing in. Headers and the libraries for Windows and Linux are needed.
- Steam running on both sides. With AppID 480 friends will see the game Spacewar.
- Check that Steam allows playing ETS2 and holding a connection with AppID 480 from one account at the same time.
