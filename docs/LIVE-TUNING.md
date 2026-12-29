# Tuning a car without restarting the game

Status: **without a restart of the game, but not while driving**. Since 0.11.0 a setup is installed while the driver is in the main menu; the "Pit stop" of the engineer does it
together with repair and fuel. The rest of this page is about changing a car without leaving the road.

The obstacle: the SDK is read-only, and the game reads car parameters from mods when a profile is loaded.

What works while driving since 2026-12-29: the stability (`g_truck_stability`, 0.5 is 100 % in the settings of the game) through the console, from "World of the game".
To be confirmed in the game. `g_suspension_stiffness` is a variable of the same kind. The exe also contains the word `reload`; what it reloads is unknown.

## Options

1. **Variants inside the mod.** Several engines, gearboxes and suspensions with different values in one mod.
   They are changed in the service of the game without a restart. Reliable, works with any version. Begin here when we make cars.
2. **A generator of variants in PitWall.** The engineer sets a grid of values (torque, ratios, stiffness), the program makes parts
   from them. One loading of the profile per grid instead of one per change.
3. **Writing the memory of the game from the plugin.** Changes on the fly, but the addresses belong to one version and a mistake
   crashes the game. Only for single player and only after checking the exact version of the exe. Not for TruckersMP.

The interface of the garage must stay the same for every option.

## Research plan

1. Find out which console commands of 1.62.4.2 reload car definitions.
2. Measure what changes without a restart when parts are replaced in the service.
3. If that is not enough, evaluate option 3 with a separate profile.
