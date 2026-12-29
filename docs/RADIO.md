# Radio

Push to talk between the driver and the engineer, with the sound of a real set. The driver plays without the HUD, so this is the main channel.

## Rules of the air

- One speaks, the others listen. While a transmission is received the talk button gives a "busy" tone and nothing is sent.
- If both press at the same moment, neither hears the other, as on a real frequency.
- Only sets on the same frequency hear each other: 440–470 MHz in steps of 12.5 kHz, six channels keep their frequencies.
- A transmission is limited to 60 seconds, so a stuck button does not block the channel.

## The way of the voice

1. Microphone, 8 kHz: band 280–3300 Hz, strong compression, soft overdrive (`Radio.start()` in `src/ui/radio.js`).
2. Frames of 40 ms, mu-law, 64 kbit/s, no codec library. Message `radio.send`: `start`, `voice`..., `end` with an id of the transmission.
3. The driver's program sends the event `radio` to everybody but the sender. Late frames are dropped when the line is slow.
4. The receiver (`Set` in the worklet) waits for three frames, then plays. It adds hiss, crackle, the click of the opening squelch and the burst of
   noise at the end. Lost frames sound like a weak signal; after 0.8 s without voice it closes by itself.
5. Loudspeaker: 380–2900 Hz with a hump at 1.7 kHz.

The sound is made at the receiver, so each side sets interference, squelch and volume to its own taste.

## Talk button

`src/app/input.cpp` reads a key, a mouse button or a button of a wheel or gamepad every 15 ms, also while the game has the keyboard.
The default is right Ctrl. The game sees the same key, so it should not be assigned there.

## Prompts for the driver

On the driver's computer the voice of the system says the metres to the place on the grid, "left", "right", "stop", "hold", then laps, warnings and
messages typed by the engineer. The start lights are five beeps, the start is a long high one. Browsers cannot route this voice through the radio
effects, so it sounds clean. A real transmission interrupts it.

## Page address

The microphone and the audio thread exist only on secure pages. `main.cpp` therefore answers `https://pitwall.invalid/` itself; nothing goes to the network.
Only the microphone permission is granted. It is opened when the radio is turned on, and closed when it is turned off.

## Not checked

Two real computers, a real wheel, a real microphone. The self-test uses a generated microphone and a second copy of the program.
