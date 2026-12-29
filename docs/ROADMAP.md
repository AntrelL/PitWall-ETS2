# Roadmap

## Next

1. **The first session with the real game**, step by step: [GAME-CHECK.md](GAME-CHECK.md). Everything below builds on what it shows.
2. Road network from the game files (`base_map.scs` and DLC) instead of the real backdrop, so that routes lead to places nobody has driven to yet. The game tells the plugin only where the car is, not the roads (asked for by the owner on 2026-12-29). In the first real session the map was nearly empty because of this. Checked: `Archive` opens `base_map.scs` of 1.62.4.2 and reads all 282 sectors of `map/europe` (`.base`, format 907); left are parsing them, the DLC archives and drawing.
3. Routes by points along these roads; along driven roads they work already — [plan](PLANS.md#routes-by-points).
4. The real sound of the game behind the driver's voice — [plan](PLANS.md#radio).
5. Linux on the driver's computer with the real game, then HUD and console there — [LINUX.md](LINUX.md#checked).
6. Car mods for 1.62.4.2 and tuning on the fly — [LIVE-TUNING.md](LIVE-TUNING.md).
7. Pit stop: repair, fuel and setups only there, money, recovery, bases — [plan](PLANS.md#pit-stop).
8. Weather forecast and rain map — [plan](PLANS.md#weather).
9. Devices: one way to connect drivers, pits, other teams and screens, with roles that change on the fly. The base for the next points — [plan](PLANS.md#devices-one-way-to-connect-everything).
10. More instruments for panels, then an Android app — [plan](PLANS.md#extra-screens-phones-tablets-small-displays).
11. Team accounting: list of drivers with their cars, entries made by the game — [plan](PLANS.md#team-drivers-their-cars-presets-and-money).
12. Several drivers at once, in one team or in rival ones, settings of a team shared with its pits — [plan](PLANS.md#several-drivers).
13. Race events: solo or several drivers, laps, places and gaps, replay with the data and camera of every driver — [plan](PLANS.md#race-events).
14. Video recorded together with telemetry, live camera of the driver — [plan](PLANS.md#video-recorded-together-with-telemetry).
15. Connection over Steam — [STEAM.md](STEAM.md).
16. Steering wheel and pedals: force and curves for every car, set by the driver or the engineer, for the PXN V10 Pro. Not a priority — [plan](PLANS.md#steering-wheel-and-pedals).
17. Smaller things: texts in the code in English instead of Russian.

## To check in the real game 1.62.4.2

The game is on the development computer since 2026-12-29. What has no tick was only simulated:

- [x] The plugin loads, `game.log.txt` shows no missing channels (2026-12-29, Windows)
- [x] Timing accuracy at a steady speed is below 1 ms: 0.03 ms measured over 637 frames (2026-12-29, Scania Streamline)
- [ ] Position and heading of the car match the map, the HUD arrows point right. Heading agrees with the movement within 0.2°; the place cannot be judged until the map has roads
- [ ] Reference point of the car: the box may have to move to the front bumper
- [ ] The HUD is visible over the game in a borderless window
- [ ] The console opens with `~` under the Russian keyboard layout, commands work, `g_set_weather` takes 0 and 1
- [ ] Fields `money_account` and `experience_points` in a 1.62 save, the level after loading is the same
- [ ] Slip: near 0 when rolling straight and in bends; scale of the wheel speed, positions and order of wheels in mods. Seen with a Scania: median 0.2 % while rolling, lock-up under full brake; bends and wheelspin are left
- [x] G-force: directions of the acceleration axes (seen by the owner, 2026-12-29)
- [x] Lamps: indicators, hazard lights, low and high beam, parking brake (seen by the owner, 2026-12-29). Warning lamps and "R" on the screen were not looked at
- [ ] Drift: the arrow leans to the side the car slides to, and stays away on a straight road
- [x] Time in the game on the map is the same as in the truck (2026-12-29)
- [ ] Dashboard on the driver's phone (1080 × 2400): both looks, both ways up, delay, changes made by the engineer
- [ ] Cities on the map match the game
- [ ] Car names from mods, the car id equals the folder in the mod
- [ ] "PitWall Setup" is visible in the mod manager and its values work
- [ ] The car mods work in 1.62.4.2
- [ ] Start guide: which point of the car the game reports; the drawing assumes the middle
- [ ] Radio: is the voice near the edge of the range too easy to understand with real microphones and unknown phrases ([what to change](PLANS.md#edge-of-the-range))
- [ ] Radio: real microphone, wheel button, the key inside the game, delay between two computers
- [ ] Driver and engineer on two real computers

## Done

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
