# Roadmap

## Next

1. Linux: the driver will use it — [plan](PLANS.md#linux).
2. Pit stop: repair and setups only there, recovery — [plan](PLANS.md#pit-stop).
3. Weather forecast and rain map — [plan](PLANS.md#weather).
4. Video recorded together with telemetry — [plan](PLANS.md#video-recorded-together-with-telemetry).
5. Everything in the list "To check in the real game" below.
6. Road network from the game files (`base_map.scs` and DLC) instead of the real backdrop.
7. Connection over Steam — [STEAM.md](STEAM.md).
8. Archives with a `.scs` inside: add a mod straight from them.
9. Tuning on the fly — [LIVE-TUNING.md](LIVE-TUNING.md).
10. Texts in the code: English instead of Russian, with Russian in the dictionary.
11. If wanted: stints, several drivers.

## To check in the real game 1.50.4.1

The game is not on the development computer yet, so this was only simulated:

- [ ] The plugin loads, `game.log.txt` shows no missing channels
- [ ] Position and heading of the car match the map, the HUD arrows point right
- [ ] Reference point of the car: the box may have to move to the front bumper
- [ ] The HUD is visible over the game in a borderless window
- [ ] The console opens with `~` under the Russian keyboard layout, commands work, `g_set_weather` takes 0 and 1
- [ ] Fields `money_account` and `experience_points` in a 1.50 save, the level after loading is the same
- [ ] Slip: sign and scale of the wheel speed, order of wheels in mods
- [ ] G-force: directions of the acceleration axes
- [ ] Cities on the map match the game
- [ ] Car names from mods, the car id equals the folder in the mod
- [ ] "PitWall Setup" is visible in the mod manager and its values work
- [ ] The car mods work in 1.50.4.1
- [ ] Driver and engineer on two real computers

## Done

- **0.6.0** Driver and engineer on different computers by IP, public repository under MIT, percentages of pedals and steering
- **0.5.0** Garage: cars from mods, setups, confirmation by telemetry. English and Russian, icon, window titles, smooth map
- **0.4.0** Full map, telemetry board, several windows, one-click updates, wheel slip, excursions, rally
- **0.3.0** Plugin on the official SDK with every frame, track editor, start lights, timing, archive with replay and comparison, HUD,
  world commands, money and level, demo mode, tests
