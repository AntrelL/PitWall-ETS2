# Roadmap

## 0.12.0

Separate features. Each can be made and finished on its own; the version is ready when all have a tick or were moved to "Later".
On 2026-12-29 the owner put general improvements first, teams next (both done); the car of the team (1) and the checks in the game (7) wait.

| # | Feature | Finished when |
|---|---|---|
| 1 | **Car of the team**: BMW E39 M5 Sport Edition in 1.62, tuned in small steps from the way it is | the owner likes the way it drives |
| 2 | **Variants of parts** in the mod, changed in the service of the game — [options](LIVE-TUNING.md#options) | another engine or suspension is fitted without leaving the profile |
| ✓ | **Pit stop with a place and a price**: only inside the box, fuel by litres or laps, cost in the journal, time in the run | done, tried in demo mode |
| ✓ | **Teams and several drivers**: teams with members, colours, boxes; a race that others join, places and gaps, data of the own team only with its key — [how](REMOTE.md#race-of-several-drivers) | done, tried with two copies in demo mode |
| ✓ | **Race events, the first part**: common start by the lights, the track reaches the guests, results are kept — [how](REMOTE.md#race-of-several-drivers) | done, tried with two copies in demo mode |
| ✓ | **Real sound of the game behind the driver's voice**, Windows and Linux — [how](RADIO.md#sound-of-the-game) | done, tried with a stand-in for the game |
| 5 | **Map, the rest**: roads of map mods, ferries, one-way roads in Britain, "fastest" — [plan](PLANS.md#routes-by-points) | a route through Britain and over a ferry is right |
| 6 | **Linux of the driver**: check with the real game, then HUD and console — [LINUX.md](LINUX.md#checked) | an evening with two computers without workarounds |
| 7 | **The list of checks below** | every line has a tick or an entry of its own here |

## Later

1. Weather forecast and rain map — [plan](PLANS.md#weather).
2. Devices: one way to connect drivers, pits, other teams and screens, with roles that change on the fly. The base for several drivers — [plan](PLANS.md#devices-one-way-to-connect-everything).
3. More instruments for panels, then an Android app — [plan](PLANS.md#extra-screens-phones-tablets-small-displays).
4. Pits: recovery of the car, own garages as bases — [plan](PLANS.md#pit-stop).
5. Team accounting: list of drivers with their cars, entries made by the game — [plan](PLANS.md#team-drivers-their-cars-presets-and-money).
6. Several drivers at once, in one team or in rival ones — [plan](PLANS.md#several-drivers).
7. Race events: laps, places and gaps, replay with the data and camera of every driver — [plan](PLANS.md#race-events).
8. Video recorded together with telemetry, live camera of the driver — [plan](PLANS.md#video-recorded-together-with-telemetry).
9. Connection over Steam — [STEAM.md](STEAM.md).
10. Steering wheel and pedals: force and curves for every car, for the PXN V10 Pro — [plan](PLANS.md#steering-wheel-and-pedals).
11. Garage: cars of the game's own "car" class (`def/vehicle/car`).
12. Texts in the code in English instead of Russian.

## To check in the real game 1.62.4.2

The game is on the development computer since 2026-12-29. What has no tick was only simulated:

- [x] The plugin loads, `game.log.txt` shows no missing channels (2026-12-29, Windows)
- [x] Timing accuracy at a steady speed is below 1 ms: 0.03 ms measured over 637 frames (2026-12-29, Scania Streamline)
- [ ] Position and heading of the car match the map, the HUD arrows point right. Heading agrees with the movement within 0.2°; the place on the roads of the map is still to be looked at
- [ ] Reference point of the car: the box may have to move to the front bumper
- [ ] The HUD is visible over the game in a borderless window
- [x] The console opens and commands work: `g_traffic 0` (2026-12-29)
- [ ] `g_set_weather` takes 0 and 1, `g_truck_stability` changes the car while driving
- [x] Money and level: the game loads the changed save, both are right (seen by the owner, 2026-12-29)
- [ ] Slip: near 0 when rolling straight and in bends; scale of the wheel speed, positions and order of wheels in mods. Seen with a Scania: median 0.2 % while rolling, lock-up under full brake; bends and wheelspin are left
- [x] G-force: directions of the acceleration axes (seen by the owner, 2026-12-29)
- [x] Lamps: indicators, hazard lights, low and high beam, parking brake (seen by the owner, 2026-12-29). Warning lamps and "R" on the screen were not looked at
- [ ] Drift: the arrow leans to the side the car slides to, and stays away on a straight road
- [x] Time in the game on the map is the same as in the truck (2026-12-29)
- [ ] Dashboard on the driver's phone (1080 × 2400): both looks, both ways up, delay, changes made by the engineer
- [ ] Cities on the map match the game
- [ ] Car names from mods, the car id equals the folder in the mod
- [x] "PitWall Setup" is visible in the mod manager and the game loads its files without errors (2026-12-29)
- [ ] The garage confirms the setup of the car being driven
- [ ] A setup installed from the main menu works after loading the profile; the file is not locked by the game
- [ ] Pit stop: after loading the save the damage is gone and the tank is right; the run goes on after loading and its time grows by the work only; a setup is fitted in the same stop
- [x] Car mods load in 1.62.4.2: Porsche 991, BMW M4 Widebody (2026-12-29)
- [ ] BMW E39 M5 and its Sport Edition, made for 1.58, load in 1.62.4.2
- [ ] Start guide: which point of the car the game reports; the drawing assumes the middle
- [ ] Radio: is the voice near the edge of the range too easy to understand with real microphones and unknown phrases ([what to change](PLANS.md#edge-of-the-range))
- [ ] Radio: real microphone, wheel button, the key inside the game, delay between two computers
- [ ] Driver and engineer on two real computers
- [ ] A race of two drivers on real computers, over the internet

## Done

- **0.11.0** All roads and cities from the game files, money and level in encrypted saves, physics of 1.62 and more values in the garage, pit stop from the main menu, traffic and stability buttons; first session with the real game
- **0.10.0** Own panels and a phone as a dashboard in two looks, panels of the driver edited by the engineer, tracks by points and guiding along driven roads, presets and history of setups, journal of money, lamps, G-force and clock on the race page
- **0.9.4** Panel of map layers, natural dropouts of the radio, review of all texts in both languages
- **0.9.3** Radio follows a microphone that is pulled out or plugged in, documentation revised
- **0.9.2** Radio as a calculated FM link, car noise, helmet microphone
- **0.9.1** Lines crossed by the front axle, new slip calculation, common volume and log, new look of the map marks, separate start texts for engineer and driver
- **0.9.0** Linux, signal loss with distance, listening to all channels, exact start signals
- **0.8.0** Radio with push to talk, voice prompts for the driver, driver mode, car setups from the command line
- **0.7.0** Starting grid with a guide, rev zones for every car, calm numbers, compass, marker types, name and colour of the driver
- **0.6.0** Driver and engineer on different computers by IP, public repository under MIT, percentages of pedals and steering
- **0.5.0** Garage: cars from mods, setups, confirmation by telemetry. English and Russian, icon, window titles, smooth map
- **0.4.0** Full map, telemetry board, several windows, one-click updates, wheel slip, excursions, rally
- **0.3.0** Plugin on the official SDK with every frame, track editor, start lights, timing, archive with replay and comparison, HUD,
  world commands, money and level, demo mode, tests
