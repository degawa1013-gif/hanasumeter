# Help wanted

So far this has been tried with very little: the [README](../README.en.md#what-has-been-tested) says with what. Everything beyond that is an assumption that somebody has to try. You needn't ask before you begin. A short issue ("I'm trying this") keeps two people from doing the same.

日本語でかまいません。報告は [Issue](https://github.com/degawa1013-gif/hanasumeter/issues) に。「動かなかった」も、同じくらい役に立ちます。

## A quarter of an hour, and you have...

| | What nobody knows yet |
|---|---|
| **an Android phone** | Does pairing work? Is the gadget still reachable with the app in the background, and do recordings arrive after an hour? Only one iPhone has been used |
| **another adapter** (ELM327, Bluetooth LE) | Is it found, does it answer? `adapter_refuses` in `hana.status` names a command it doesn't know. An adapter whose Bluetooth name holds none of the words in the README isn't even tried: tell us its name |
| **a petrol, diesel or hybrid car** from about 2008 on | Do speed and revs appear within a minute, and do coolant, fuel and outside temperature agree with the dashboard? Ask Muse for `hana.car`: how many of the official numbers answer? |
| **an electric car** | Does it give official values after all, or does the screen say "No answer from the car"? Either answer helps, with make, model and year |
| **a Nissan Leaf** that isn't a ZE1 with 40 kWh from Japan | Does the gadget recognise it by itself? If not, Muse can load the built-in file: `hana.car {"action":"load","text":"leaf"}`. Stay in P for three minutes, then ask for `hana.car`. How many of the numbers answer, and do charge, power and temperature agree with the dashboard? |
| **another M5Stack** (Core2 v1.3, v1.0, AWS, Tough, CoreS3, SE, Lite, StackChan) | Does it start, draw, hear? Please go by [BOARDS.md](BOARDS.md) and save what is on it first |
| **a GPS unit for M5Stack**, or any receiver with NMEA | Is it found, is the place right, does the height settle? Only simulated so far |
| **a Leaf ZE1 with tyre pressure sensors** (sold outside Japan) | Do 743 220E25 to 220E28 hold the pressures? |

## An evening or a weekend

- **Find out what your car's own numbers mean.** Once for each model, with Muse, the driver and two ordinary drives: [NEWCAR.md](../components/hana/NEWCAR.md). Share the file, also a half-finished one (in the [discussions](https://github.com/degawa1013-gif/hanasumeter/discussions/categories/show-and-tell) until the gallery is open).
- **Find out what one more number means,** in a car that has a file already. Even in the built-in file of the Leaf about 300 of 440 numbers are recorded and understood by nobody. `before` and `after` in `hana.car` show what changes when you switch something on.
- **Your make in the table of computers.** [who.tsv](../components/hana/cars/who.tsv) says at which address each make has its airbag, brakes and steering, and from where that is known. What isn't in it is asked only while parked, but an airbag shouldn't be asked at all. A line with a source helps everybody with that make.
- **Weak cells in an electric car's battery that has some.** The one it was tried on has none. Does `hanadata.py weak` find what a workshop finds?
- **Heights in town.** The climb without GPS (in a car whose file holds its weight and drag, as the Leaf's does) has been compared with a map on one long motorway drive. In stop-and-go traffic with known heights nobody has checked it.
- **Another language.** The gadget's own screens and alerts speak English and Japanese (the two-language texts `T("...", "...")` in `components/hana`), so do the gallery and the skills.
- **Build it on macOS or Windows** and write down what was different.

## You write programs

- Comments in many files are still in Japanese. Translate them in the files you touch.
- Adapters are chosen by words in their Bluetooth name. Asking every adapter that offers one of the known services would be better, but must not disturb other people's devices.
- Cars with 250 kbit/s: the gadget waits for the driver's touch before it tries that speed. Listening first (`ATCSM1`, `ATMA`) would be better, but needs somebody with such a car and an adapter to try it on.
- The Wi-Fi build (`TRANSPORT=wifi`) compiles; nobody has run 0.6.0 with it.
- Other screens: the drawing engine is tested from 128x128 to 1280x720, but power and screen of an M5Stack StopWatch or Tab5 are missing in `hana_chips.c` and `hana_hw.c`.
- What the gallery costs on a real, busy Cloudflare account: so far it ran only on Cloudflare's local runtime.

What must not change is short: [the rules that don't bend](../CONTRIBUTING.md#rules-that-dont-bend).
