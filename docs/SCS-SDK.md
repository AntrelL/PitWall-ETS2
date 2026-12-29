# Plugin and the SCS SDK

`thirdparty/scs-sdk` holds the official SDK 1.14 without changes. **Do not replace it with your own headers.**
Before 0.3.0 they were written by hand: the parameter structure lacked `unregister_from_event`, so registering channels called
another function, and some channel names were wrong. Telemetry did not work.

## Rules for the plugin

- The code runs inside the game: a mistake in the plugin crashes the game.
- Callbacks only copy values. No waiting, no memory allocation, no exceptions.
- A missing channel is written to the game log and does not disturb the others.
- Channels are registered with the flag `no_value`: the value is reset when there is no car.

## About the data

- Speed is negative in reverse.
- Steering is positive to the left.
- Wheel speed is in rotations per second, not radians.
- Throttle, brake and steering come from the `effective` channels: what the car really applies.
- Fuel is `truck.fuel.amount`, oil pressure is `truck.oil.pressure`.
- The SDK does not report slip. `measureSlip` compares the speed of the wheel surface with the speed of the ground under that wheel: velocity of the body
  (`truck.local.velocity.linear`), yaw rate and position of the wheel, so bends do not look like slip. The rolling radius is learned while the car
  rolls straight without effort, because a loaded tyre is smaller than its files say.
  Side drift is calculated by the program: the angle between the nose of the car and its movement.
- Gear ratios, final drive and rev limit come with the truck configuration event.

## Checking in the game

`Documents\Euro Truck Simulator 2\game.log.txt` must contain `[PitWall] telemetry plugin ready`.
Lines `channel is not available` show missing channels.

## Limits of the SDK

The telemetry SDK only reads. It cannot change the car, the weather or the navigator route, and it does not report the weather.
Another part of it (`scssdk_input.h`) can create a virtual input device; it is not used yet.
