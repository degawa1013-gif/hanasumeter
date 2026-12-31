# The gadget's hardware

This is for you, Muse. You can inspect the gadget, add support for a sensor or an unrecognised component, and correct the display colours. No firmware update is needed. Read PROGRAMS.md first: everything below is used from the same programs.

| Want | Use |
|---|---|
| what board is this, which parts answer, what is plugged in | `hana.hardware` without parameters |
| does everything work | `hana.hardware {"action": "test"}` (about 8 seconds; it beeps and buzzes, so tell the user) |
| colours, orientation, brightness, touch, microphone, speaker, battery percentage | `hana.hardware {"set": {...}}`, then `{"action": "keep"}` |
| where it is, height above the sea | plug a satellite receiver (M5Stack GPS unit or anything that sends NMEA) into port A or C: the gadget finds it by itself when it starts and when a drive begins, and records it; plugged in later: call `hana.hardware`, which looks for it at once. A program that keeps trying an absent sensor on port A gets in the way: stop it first. `hana.hardware` says whether it is there, `car.get('lat')`, `'lon'`, `'altitude'`, `'gpsSpeed'`, `'heading'` give the values |
| a sensor, relay, lamp, motor ... on the gadget's sockets | a program with `hw` |
| a part the gadget doesn't know | a program with `hw` and `hw.provide` |

Work like an engineer: look (`hana.hardware`), read the data sheet on the web when you don't know a part, change one thing, look again. The parts list gives the I2C addresses that really answer; what isn't in it isn't there.

## Corrections: `set`

`{"set": {"screen": {"swap_colors": true}}}` works at once, **for 60 seconds**. Ask the user whether it is right, then call `{"action": "keep"}`. Without it everything goes back by itself (also when the power goes), so you may try things that could make the screen unreadable. `undo` goes back at once, `reset` tries the factory state. `null` removes one value.

- `screen`: `invert` (negative picture), `swap_colors` (red and blue exchanged), `upside_down` (also turns touch), `dimmest` (0-100: how bright 1% brightness really is; raise it if the screen goes dark at low settings)
- `touch`: `flip_x`, `flip_y`, `swap` (x and y exchanged), `offset` [x, y] in pixels, `scale` [x, y], `sensitivity` (default 22; lower reacts to lighter touches). Ask the user to touch a corner, then read `last_touch` in `hana.hardware`: you see how far off it is.
- `microphone`: `gain` (0.1-8, default 1). `speaker`: `gain` (0.1-2)
- `motion`: `axes`, e.g. `["y", "-x", "z"]`: which axis of the sensor points to the right, to the top and out of the screen
- `battery`: `full` and `empty` in volts, if the percentage is wrong
- `boot`: extra writes to the gadget's own parts at every start, `[[address, register, value], ...]` in decimal

## `hw`: things on the sockets, from any program

The grey or red socket on the side is port A (I2C): most M5Stack "Units" with a red plug go there. `hw.ports` tells which pins port A, B (black: analog and digital) and C (blue: serial) have on this board; B and C need a base or a cable. `hw.pins` are all pins you may use, `hw.board` the name.

```js
// Temperature sensor SHT4x (0x44) on port A: the cabin temperature for every screen, as shared.cabin
const sensor = hw.i2c(0x44);
function update() {
  try {
    sensor.send(0xfd);                                // start a measurement
    setTimeout(() => {
      const b = sensor.receive(6);
      shared.cabin = Math.round((-45 + 175 * (b[0] * 256 + b[1]) / 65535) * 10) / 10;
    }, 15);
  } catch (e) { shared.cabin = NaN; }                 // not plugged in: keep trying, show no old value
}
```

- `hw.scan()` → addresses that answer on port A; `hw.scan('inside')` → the gadget's own parts.
- `hw.i2c(address)` (port A) or `hw.i2c(address, 'inside')` → `.read(register, count)`, `.write(register, ...bytes)`; for parts without registers `.send(...bytes)`, `.receive(count)`. Bytes come as a `Uint8Array`. If nothing answers it throws, and says what does answer: catch that, so that the program can be installed before the part arrives and survives it being pulled out.
- `hw.pin(26)` → `.write(1)`, `.read()`, `.analog()` (millivolts), `.pwm(hz, duty 0-1)` (four pins at most), `.mode('up' | 'down' | 'in' | 'out' | 'open' | 'off')`
- `hw.leds(26, ['#f00', '#0f0', ...])`: a strip of WS2812 or SK6812 lights, up to 300
- `const s = hw.serial({port: 'C', baud: 9600, line: text => {...}})` (or `rx`, `tx` pins, `data: bytes => {...}`) → `s.write(...)`, `s.close()`: serial things; one at a time. A satellite receiver needs none of this
- `hw.provide('battery', () => percent)`, `'accel'` (() => [x, y, z] in g), `'touch'` (() => [x, y] or null): your program stands in for a part that the gadget doesn't know. A battery percentage can be put right on every gadget; `accel` and `touch` are refused where it has that part itself. When the program stops, that is over a moment later. See "Unrecognised touch controllers".

Put it into a background program (`hana.program`) and hand the values to the screens in `shared`: they get a history there. Each I2C exchange takes about a millisecond; read slow things every few seconds, not in every frame. Never wait in a loop: use `setTimeout`.

**Trying it.** The trial run reads the real parts, so you see at once whether they answer, but it writes to none: `write` and `send` of an I2C part, a pin as output, `pwm`, `leds`, serial output and `provide` are only listed, and what would be refused is refused here, too. The pins and the serial port of a program that is running are left alone. Many sensors answer only after they have been told to measure; the trial then gives zeros and says so. Rehearse such a program with pretended answers. That also works without the part at hand: `"with": {"i2c": {"0x44": {"receive": [102, 102, 147, 128, 0, 162]}}}` (25 °C, with the right checksums), for registers `{"0x68": {"0x75": [25]}}`. Plugging in and pulling out: `"i2c": {}, "then": [{"at": 5, "i2c": {"0x44": {...}}}]`.

**What is refused.** The power chip (0x34) feeds the processor, the memory and the battery charger; a wrong value there can destroy the gadget. Only its registers for the screen light, the vibration motor, the lamp and measuring can be written; everything can be read. The motion sensor (0x68, 0x69) and the touch chip (0x38, 0x2E) can only be read, by programs and by `boot`: by them the gadget knows that the car stands and that a finger is on the glass. The clock chip is read-only too, and the pins of the screen, memory, sound and USB aren't available. The car is a different matter: it is only ever read, with `car.read`.

Relays and motors: think about what happens when the gadget restarts (pins go back to input). Don't drive anything in the car that matters for safety.

## Models

The same programs run on every model; `hw.board` and `hana.hardware` say which one this is, `hw.pins` and `hw.ports` what it has. Differences worth knowing:

- On a connected meter with a microphone, two quick taps in the same place start a conversation when parking is confirmed (0.6.2). This works even on custom screens.
- Core2 (all versions): the strip below the screen starts a talk. Core2 for AWS has 10 lights on pin 25: `hw.leds(25, [...])`.
- Tough: no microphone, vibration or motion sensor; the user talks to you in the phone app.
- CoreS3, SE, Lite, StackChan: no strip and no vibration; a swipe up from the bottom edge starts a talk, so keep buttons out of the lowest 24 pixels. The SE has no motion sensor either.
- If no vibration motor is there, `hana.vibrate` does nothing: use a sound or the screen as well.

## Unrecognised touch controllers

On a new model `hana.hardware` may show no touch chip among the parts. Then a program that reads the chip (or buttons on the sockets) and provides `touch` makes the pages usable: taps, drags, turning pages, touching a notice away. It does nothing else. What only a person may do needs a finger on a touch chip the firmware knows, and is not offered here: opening the microphone (the user talks to you in the phone app), approving a phone, setting the gadget up again by holding the strip, and saying that the car is parked. Without the last one, trouble codes, brakes, steering and shifter, and numbers the car has never answered (the official ones apart) stay unread with this gadget; `hana.car` says so. (Not in a Leaf ZE1: its built-in file tells the gear.) A provided `accel` is for programs only (`device.accel`): whether the car stands, the gadget judges by its own sensor or not at all.

## Finding out about an unknown part

1. `hana.hardware`: which address answers, and is it called "unknown"?
2. Search the web for the address together with the board's name; M5Stack's documentation lists the parts of every model.
3. Read the chip's identity register first (`hw.i2c(address, 'inside').read(0x00)` and the one the data sheet names) and compare.
4. Write a small program that logs the values with `console.log`; read them in the answer, or later with `hana.program` (`console_of_<name>`).
5. When they make sense, provide or share them, and note in `workspace/hana-log/hardware-notes.md` what you learned about this gadget.
