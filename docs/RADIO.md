# Radio

Push to talk between the driver and the engineer, with the sound of a real set. The driver plays without the HUD, so this is the main channel.

## Rules of the air

- One speaks, the others listen. While a transmission is received the talk button gives a "busy" tone and nothing is sent.
- If both press at the same moment, neither hears the other, as on a real frequency.
- Only sets on the same frequency hear each other: 440–470 MHz in steps of 12.5 kHz, six channels keep their frequencies.
- "Listen to all channels" hears every one of the six. For 6 seconds after a call the talk button answers on the channel of the call,
  then it returns to the chosen one. The channel in use is underlined.
- A transmission is limited to 60 seconds, so a stuck button does not block the channel.

## The way of the voice

1. Microphone, 8 kHz: band 280–3300 Hz, strong compression, soft overdrive (`Radio.start()` in `src/ui/radio.js`).
2. Frames of 40 ms, mu-law, 64 kbit/s, no codec library. Message `radio.send`: `start`, `voice`..., `end` with an id of the transmission.
3. The driver's program sends the event `radio` to everybody but the sender. Late frames are dropped when the line is slow.
4. The receiver (`Set` in the worklet) waits for three frames, then plays. It adds hiss, crackle, the click of the opening squelch and the burst of
   noise at the end. Lost frames sound like a weak signal; after 0.8 s without voice it closes by itself.
5. Loudspeaker: 380–2900 Hz with a hump at 1.7 kHz.

With distance from the nearest "Pits" marker the signal gets worse: clear up to 800 m, then fading, crackle and hiss, hardly audible at 6 km.
It can be turned off; without such a marker the signal is always good.

The sound is made at the receiver, so each side sets interference, squelch and volume to its own taste.

## Talk button

`src/app/input.cpp` reads a key, a mouse button or a button of a wheel or gamepad every 15 ms, also while the game has the keyboard.
The default is right Ctrl. The game sees the same key, so it should not be assigned there.

## Volume

The speaker in the top bar is the common volume of the program: radio, signals and voice. It starts at 50 %, which is a quarter of the full
amplitude. The volume on the radio page is only that of the radio.

## Prompts for the driver

In a race everything the driver hears is real: the engineer on the radio and the [start signals](#start-signals). The voice of the computer
is off and only meant for trying things alone; it says the metres to the place, laps, warnings and typed messages. Without a Russian voice in the system it
speaks English. Prompts recorded by a real person are [planned](PLANS.md#recorded-prompts).

## Start signals

`race.countdown` gives the seconds to the first light and to the start by the clock of the game. `Radio.countdown()` orders every sound up to
0.15 s ahead for its exact time and subtracts the delay of the sound card. What is left is the age of the last frame, about 20 ms.

All of this happens on the driver's computer. Lap times come from the physics time that the plugin writes for every frame, so neither the
network, nor the refresh rate of the interface, nor the sound can change them. The engineer only sees the result a little later.

## Page address

The microphone and the audio thread exist only on secure pages. `main.cpp` therefore answers `https://pitwall.invalid/` itself; nothing goes to the network.
Only the microphone permission is granted. It is opened when the radio is turned on, and closed when it is turned off.

## Not checked

Two real computers, a real wheel, a real microphone. The self-test uses a generated microphone and a second copy of the program.
