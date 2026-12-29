# Hanasumeter

![Muse enlarges the 72% reading and adds battery temperature](docs/demo.en.gif)

*Demo while parked, with sample data. Edits sped up.* [Still](docs/demo.en.png)

[日本語](README.md) · **English** · [Get started](#getting-started) · [Hardware](#what-you-need) · [Test results](#what-has-been-tested) · [Safety](#safety) · [Feedback](#feedback-and-contributions)

**See battery charge and temperature side by side on an M5Stack in your 40 kWh Nissan Leaf ZE1.**

**[Install Hanasumeter on your M5Stack and connect it to your Leaf →](https://degawa1013-gif.github.io/hanasumeter/?lang=en)**

Use Chrome or Edge on a computer for installation. Already installed? Skip ahead to pairing your phone or connecting to your car.

On long drives home in my Leaf, I kept wondering how hot the battery was getting. Constantly checking it wore me out, so I built this.

“Let me know if the battery goes above 40°C.” “Make the percentage bigger.” While parked, ask [Muse](https://muse.ai) on your phone to change the alert or layout. No coding required.

> **0.6.0 preview · No road test yet.**
> The 553 km drive was recorded with **0.5.0** in a 2018 Nissan Leaf ZE1 (40 kWh, Japan). We tested a development build of 0.6.0 on a Core2 v1.1. The distributed firmware has not been installed on hardware or tested on the road. [Test results and limitations](#what-has-been-tested)

## Getting started

1. **Check your model.** The development setup used an M5Stack Core2 v1.1, a Bluetooth LE ELM327-compatible OBD-II adapter and an iPhone running Muse. Check [equipment and compatibility](#what-you-need) before buying anything.
2. **Install from your computer.** Back up the M5Stack first. Installation overwrites its contents. Connect it with a USB data cable. Open the [installer](https://degawa1013-gif.github.io/hanasumeter/?lang=en). Use [your Muse SDK token](https://gadgets.muse.ai/settings/sdk-tokens) to complete the installation. Keep the token out of chat.
3. **Pair it with Muse on your phone.** Turn on Bluetooth. In Muse, go to Settings → Devices → Developer mode and allow community devices. Return to Devices, tap **+**, choose `MuseGadget-XXXXXX` and confirm on the M5Stack screen.
4. **Connect to your Leaf while parked.** Read the [safety notes](#safety) and your owner’s manual. Park safely, select P and set the parking brake. Secure the display and power it from the car’s USB port. Plug the adapter into the OBD-II socket under the dashboard on the driver’s side. Hold the brake, press the power button and look for READY.

The M5Stack restarts once on first use. When you see **battery charge and temperature**, stay in P for about three more minutes to let the initial checks finish. No test drive is needed.

The default charge reading can differ from the percentage on the Leaf’s dashboard. The device alert defaults to **above 45°C**. The 40°C alert is a customization example.

<details>
<summary>Need help? Send this message to Muse on your phone.</summary>

```text
Read https://raw.githubusercontent.com/degawa1013-gif/hanasumeter/main/setup.md and help me set up the dashboard with the equipment I have. Guide me one step at a time until I see the readings while parked.
```

[Detailed setup and troubleshooting guide](setup.md)

</details>

If you try it, please [tell us which step you reached](https://github.com/degawa1013-gif/hanasumeter/issues/new?template=leaf.yml). Reports are public. Please omit VINs, locations and tokens.

No car or hardware handy? [See a simulated Leaf drive on your computer or phone](https://degawa1013-gif.github.io/hanasumeter/play/?run=climb&lang=en).

## The gallery

What makes a display easy to read in your car? The gallery is a place to share your own designs, suggest ideas and try screens that others have made. It isn't open yet. In the meantime, we’d love to see your designs in [Discussions](https://github.com/degawa1013-gif/hanasumeter/discussions). You can also [run the gallery locally](community/).

Each screen runs real code with simulated vehicle data, so you can try it without a device. You can like a screen, install it on your own dashboard or choose **Remix** and send the suggested prompt to Muse to adapt it. You can also share car files.

## What you can say

**To try it without a car, send this message to your own Muse.**

```text
Read https://degawa1013-gif.github.io/hanasumeter/play/muse.txt and show the Leaf’s charge in large digits, battery temperature at bottom left and range at bottom right. Turn the temperature orange above 40°C. Send me a simulated drive GIF or a link here.
```

Try a [coastal drive](https://degawa1013-gif.github.io/hanasumeter/play/?run=coast&lang=en), a [gas car tachometer](https://degawa1013-gif.github.io/hanasumeter/play/?run=sprint&lang=en) or the [oil temperature challenge](https://degawa1013-gif.github.io/hanasumeter/play/?run=summer&game=1&lang=en).

![Eight dashboard examples showing speed, battery level and other readings](docs/gallery-prompts.png)

Available readings depend on the [vehicle](#which-cars).

- "Show me the speed, as big as it gets." · "Bigger." · "The one before was better."
- "How many times did I brake hard?"
- With a GPS unit plugged in: "How far did we climb today?" The height above the sea, the place, and a track for your maps.
- "Any trouble codes?" While parked, the gadget checks the computers listed in the car file, or just the engine if there is no file. It does not clear codes.

With an engine:

- "Revs and coolant like the gauges of an old roadster." · "Tell me when the engine is warm, and at once above 105 degrees."
- "How long did the engine idle this week?" · "How much fuel is left?" (Not every car tells.)

Electric, once there is a car file:

- "Just the charge, as a candle." · "Power and charge, like in a laboratory." · "Tell me when the battery is above 40 degrees."
- "Is there a weak cell?" It compares how far each cell sags under load during your drives.

## Which cars

What the gadget knows about a car stands in a text file ([docs/CARFILE.md](docs/CARFILE.md)): where its computers are, what they answer, what the numbers mean.

| Car | What you get | Tried |
|---|---|---|
| **By itself:** petrol, diesel and hybrid cars that answer standard OBD-II requests | automatically records the values the car reports, such as speed, revs, coolant temperature and fuel level | simulated: petrol and hybrid, with short and with long addresses (29 bits, Honda for example), also on the emulated gadget |
| **With a car file:** a car whose numbers somebody has named | everything the file names. The one for the [Nissan Leaf ZE1](#the-nissan-leaf-ze1) is built in; the place for others is [the gallery](#the-gallery) | Leaf ZE1 on the road with 0.5.0. Loading and switching files tested in simulation with 0.6.0 |
| **Neither:** most electric cars, and in all others whatever goes beyond the official values | nothing yet. For some models, Muse can help [identify the readings](#naming-the-numbers). You can share the resulting file | simulated |

**Finding out which car it is.** When the adapter is there, it asks for the official values, in the short and the long form of addresses, and then the one question by which it knows the car whose file is built in. If it needs another file than the one it began with, it starts again once by itself. Moved to another car later, it finds that out, too.

In a car without a file it says once how many official values there are, and Muse asks you for make, model and year: there may be more to find. If no computer answers although the car's USB gives power, the screen says "No answer from the car": either the car is off, or it is one the gadget doesn't know yet. Then tell Muse which car it is.

### Naming the numbers

Muse does that together with you ([NEWCAR.md](components/hana/NEWCAR.md)): two sittings while parked, in which you read numbers from the dashboard and work switches, and two ordinary drives. Which numbers there are has to be known first, because the gadget never tries one after another. Some cars say it themselves: the computers of a Leaf keep lists of their numbers, and by what people report so do those of many older Japanese cars. Most newer cars don't. For them Muse needs a public collection that knows the model ([OBDb](https://github.com/OBDb) has hundreds of them); a car with neither tells this gadget nothing more. If you’re deciding whether to buy the hardware, please check whether data is available for your model first.

A program then compares everything the car answered with what is known (official values, motion sensor, clock, what you read aloud) and proposes names, each with its reason and a grade. It finds speed, odometer, revs, gear, charge, cells and every switch you work; current and voltage only in some cars. It does not find battery health, most temperatures or limits; those need somebody who knows. The result is a file that the next owner of that car loads; there its names count as "probably" until they have held on that car, too.

How far that goes, measured: in 36 invented cars that keep such lists, beginning with the file the program itself writes, it named about 500 of the 976 quantities it could see. About 230 of them it called sure on the first evening and about 340 after a second day with the gadget, because the number itself was right on that car: compared with what the driver read aloud, with a switch they worked, or with an official value on two days; the others are "probably". Every one was compared with what the car really did, and none was wrong. In 660 such cars it was one in 3,000 of the sure ones and one in 500 of the others, nearly always a twin of the real number that lags a little behind it. On a real Leaf's recordings with all names hidden an earlier version found 3 to 12 names after a single drive of half an hour and 19 after a whole day, of 149 that moved.

### The Nissan Leaf ZE1

On the 40 kWh Leaf ZE1, Hanasumeter records raw responses for about 440 identifiers. The built-in car file maps 139 of them to 268 values.

- Voltage readings for all 96 cells and a comparison of voltage drops during normal driving.
- Charge counts by temperature and state of charge, operating hours and the car’s own estimates of battery wear.
- Road grade and elevation change estimated from motor output and acceleration, and energy use by category.
- The temperatures of motor, inverter, battery and coolant, and trouble codes from 27 computers.

We haven’t tested first-generation Leafs or models with batteries larger than 40 kWh.

## What you need

| What | Which |
|---|---|
| Car | any with an OBD-II socket, from about 2008 on. What it tells: [see above](#which-cars) |
| Gadget | M5Stack Core2 v1.1 (tested). Shops now sell its successor v1.3 instead (about 45 US dollars at M5Stack in 2026). That one, v1.0, for AWS, Tough, CoreS3, CoreS3 SE and StackChan are written and emulated, never run on real hardware (see [test coverage and precautions for each board](docs/BOARDS.md)). Tough and CoreS3 SE have no motion sensor: they read the official values and a Leaf ZE1, nothing else |
| Adapter | A Bluetooth **LE** ELM327 adapter (service FFF0, 18F0, FFE0 or E7810A71) whose Bluetooth name contains obd, vlink, vgate, veepeak, carista, viecar, kiwi or elm327. Really used: one unbranded clone that says `ELM327 v1.5`, Bluetooth name `OBDII`. One with a maker's name costs about 25 US dollars (2026). The first one that works is remembered; to change it, take the old one out and tell Muse "forget the adapter" (`hana.configure`): nothing else is lost |
| In the car | a USB socket and a USB-C cable for power, and something that holds the gadget firmly: its motion sensor feels whether the car stands |
| GPS (optional) | M5Stack GPS unit, or any receiver that sends NMEA, in the red socket. Found by itself. Only simulated so far |
| Phone | The Muse app is required. We tested one iPhone. Android is untested. The gadget connects over Bluetooth, so tethering is unnecessary |
| Muse | an account, and a [Gadget SDK token](https://gadgets.muse.ai/sdk-terms) of your own. Muse isn't offered in every country, and free use has a weekly limit: look first |
| Computer | once, to install: any with Chrome or Edge; to build it yourself, Linux (macOS untried) with [ESP-IDF](https://docs.espressif.com/projects/esp-idf/) v6.0.3 |

## Safety

This thing is connected to a car. Please read this part.

- **It only reads.** The only requests it can send are "read data" (services 0x01, 0x21 and 0x22) and "read trouble codes" (0x19 02; at an engine also 0x03 and 0x07, the official way). There is no code for writing, clearing, resetting or controlling anything, also not for Muse, and not for a car file from a stranger: every request is written by one function, from checked digits.
- **Who may be asked** is decided by a table in the firmware, by address and make, never by what a file calls a computer. Brakes, steering and shifter: only while the car is parked. Airbag, cameras, keys and telematics of the makes in that table: never, with one exception (the Leaf ZE1, below). An address the table doesn't know is asked only while parked. In a make it doesn't know, that may be an airbag, too.
- **Parked** means that three witnesses agree: the car's official speed is 0, the gadget's motion sensor has felt nothing for three seconds, and you have touched "It is parked" on the screen. What a car file calls the gear isn't believed. The make stands large above the button, and your touch confirms it. A car that gives no official speed, like most electric ones, has only two: your touch and ten quiet seconds. The first movement ends it, and no request goes out later than half a second after that look.
- **What only you may do needs your finger** on the gadget's own glass, put down after the question could be read: saying that the car is parked, approving a phone, setting the gadget up again. No page and no program can do it for you.
- **A computer that goes silent or says "busy"** has to answer a question it knows before it gets a new one. If it doesn't, also a minute later, it is left alone until the car has slept (two hours at most), and the number after which it went wrong isn't asked again: not on another day, not with another file. Only when the car is switched off right after such a number, or its answer gets lost, can the gadget not tell; then it may be asked once more. What the computer said last leaves the screen after about twenty seconds, or after four minutes for what is read once a minute. If one of your alerts was watching it, the gadget tells you once that it can't any more.
- **New numbers only while parked, and none by trial.** The official values are asked from the start, also on the road. Anything else that this car has never answered is tried for the first time while it is parked. What a car has answered counts in that car only: after every connection it first shows, by lists it keeps itself, that it is still the same one. In another car everything begins anew. The gadget asks for what the car file names, plus what the car's own lists name; it never tries numbers one after another. (Once, a brute-force scan left the on-board charger of the author's Leaf answering "busy" to diagnosis until the car had slept. That range is blocked now.)
- **The adapter draws from the car's 12 V battery all the time, also while the car is off.** If the car stands for more than a few days, take it out: a flat 12 V battery is the likeliest harm this project can do.
- **Some owner's manuals** advise against plugging anything but a workshop's tester into this socket. Look into yours.
- **When the car is switched off**, the gadget leaves it alone so that it can sleep: a minute after the USB power has gone. If the socket stays on, it asks once a minute at most after ten minutes of standing, and nothing at all after an hour.
- **In a Nissan Leaf ZE1**, the gadget checks that the car is parked without a confirmation tap. It asks the car for gear and speed right before every request to brakes, steering, shifter, airbag, driver assistance or telematics, and sends that request only in P. Airbag, driver assistance and telematics: trouble codes only, and only when you ask for them. About twenty basic readings of battery, main computer and dashboard are asked from the start, also on the road. The gadget can read this car's switch, too, and leaves the car alone a minute after it is off.
- All of this is tested against a simulated car, including drivers who shift to D at the worst moment ([test/car/](test/car/)). Still: no warranty, at your own risk, and mind the law about screens in cars where you live. Look at the road.

## Privacy

- The recordings (speed, temperatures, everything the car answers) go to **your own Muse workspace, a computer run by Meta**, through the Muse app. Without that, nothing leaves the gadget. There is no other server.
- The gadget skips identifiers known to contain VINs, part serial numbers, key and anti-theft data, or door and start histories. If it detects a VIN in another response, it discards the response and stops querying that identifier. It can miss unfamiliar formats. Please check recordings for identifying information before sharing them.
- Recorded, with the second: what the car tells while it is awake; with a car file that is also when a door, a belt, a light or a switch changes. Whoever shares the car should know.
- The gadget has no GPS of its own; plug one in, and every position is recorded, too. Without one the shape of the road can still be worked out from the recording, and someone who knows where a drive began could lay it on a map. Treat the recordings accordingly.
- When you talk to the gadget, your voice goes to Muse. The microphone opens when you touch the screen for it, or when a program you had made calls for it (at most once a minute); the screen shows that it is listening. The self-test that Muse can start listens for about a second, too, and reports only how loud it was.
- To delete: tell Muse to delete `workspace/hana-log`. If you go on using the gadget, it puts its manuals there again after its next start. On the gadget: hold the middle of the strip below the status page for 5 seconds. **That erases everything on it at once:** pairing, screens, programs, alerts, settings and every recording that hasn't been sent. Your SDK token stays: before you give the gadget away for good, erase that, too, with `esptool` ([below](#install)), or install once more from the installer page, tick "Erase device", and enter no token.
- **If you give one to somebody else, tell them this first.** The SDK terms ask for it, too. They also say that at most 50 gadgets with your token may go to others, and that none may be sold.

## Install

**From your browser**, use Chrome or Edge on a computer. The [installer](https://degawa1013-gif.github.io/hanasumeter/?lang=en) sends the firmware and your own SDK token to the M5Stack over USB.

**Or build it yourself**, with ESP-IDF v6.0.3 in `~/esp/esp-idf-v6` (or `IDF_PATH` set):

```sh
# 1. keep what is on the gadget now (esptool: see below)
~/esptool/bin/python -m esptool -p /dev/ttyACM0 read-flash 0 0x1000000 ~/backup.bin

# 2. your SDK token, one line, readable only by you
mkdir -p ~/.config/muse-gadgets && (umask 077; echo 'CONFIG_GADGET_SDK_TOKEN="mgst_..."' > ~/.config/muse-gadgets/sdkconfig.sdk_token)

# 3. build and flash (fetches the right version of the SDK; CoreS3 family: BOARD=cores3)
./build.sh flash /dev/ttyACM0
```

Then add the gadget in the Muse app, touch its screen when it asks, plug the adapter into the car and switch the car on (ignition or READY, not only ACC). What comes then [depends on the car](#which-cars). In a Leaf ZE1 stay in P for three minutes the first time: most of its numbers are tried only there.

The built-in screens and alerts are in English, or in Japanese when the phone is on Japan's time; the ones Muse makes for you are in your language. Say "use miles and Fahrenheit" or "speak Japanese" to change them (`hana.configure`). The clock follows the phone's time zone. Touch the screen, or swipe, to change the page; the last one is the status page.

**Upgrading from 0.5.0?** Back up first and leave “Erase device” unchecked. After the update, ask Muse to copy only missing files from `workspace/leaf-log` to `workspace/hana-log`, keeping the originals. [Changes](CHANGELOG.md)

**esptool** saves, restores and erases the gadget from any computer:

```sh
python3 -m venv ~/esptool && ~/esptool/bin/pip install esptool
# on Windows: py -m pip install esptool, and below  py  instead of  ~/esptool/bin/python  and  backup.bin  instead of  ~/backup.bin
```

| To | Command |
|---|---|
| Keep what is on it now (your token is in this file, too: give it to nobody) | `~/esptool/bin/python -m esptool -p PORT read-flash 0 0x1000000 ~/backup.bin` |
| Back to how it was | `~/esptool/bin/python -m esptool -p PORT write-flash 0 ~/backup.bin` |
| Erase everything, your token too | `~/esptool/bin/python -m esptool -p PORT erase-flash` |

To build without your token, for others: `PUBLIC=1 ./build.sh`.

## How it works

```
car ─ OBD adapter ─BLE─ gadget ─BLE─ phone (Muse app) ─ Muse
                          │                              │
      reads, records, warns, draws          writes programs, answers, analyses
```

- **Reading** ([components/hana/](components/hana/)): what a screen needs first, then everything else in fair turns, 6 to 10 answers a second. Recorded as CSV every few seconds, and raw, compressed, every change. Four megabytes of storage bridge about eight hours without a phone.
- **Car files** ([components/hana/cars/](components/hana/cars/)): two are built in, "any car with the official values", with which a new gadget begins, and the Nissan Leaf ZE1. Others are loaded by Muse, kept in the flash, checked line by line; a damaged one falls back to the one before.
- **Programs** ([PROGRAMS.md](components/hana/PROGRAMS.md), written for Muse): plain JavaScript on one 320x240 canvas, as in a browser, plus `car.*`, `hana.*` and `sci.*`. Screens, and programs that run in the background.
- **Rehearsal:** before anybody sees a new program, the gadget runs it with sample values in twelve situations (driving, braking, charging, freezing morning...), and Muse gets the pictures and mends what looks wrong. It reads the parts that are plugged into the gadget, but writes to none of them. A program that hangs, eats memory or crashes can't take the gadget down.
- **Drawing** ([components/canvas/](components/canvas/)): a canvas engine of its own: the 2D API without patterns and filters, checked against Chrome picture by picture; only what changed is painted again.
- **Knowledge** ([CAR.md](components/hana/CAR.md), [hanadata.py](components/hana/hanadata.py)): the table of named values and the program that turns recordings into tables, weak cells, climbs and energy. [hanacar.py](components/hana/hanacar.py) is its other half: it finds out what the numbers of a car without a file mean.

## What has been tested

| What | How far |
|---|---|
| Real car: Nissan Leaf ZE1 (2018, 40 kWh, Japan), with one Core2 v1.1, one adapter, one iPhone | parked and charging: reading, trouble codes, talking, recording |
| 0.5.0 road test | 553 km in one day with five fast charges. Readings paused during conversations with Muse, leaving gaps in 80 of the 451 driving minutes. The adapter disconnected 93 times. We changed the reading and reconnection logic in 0.6.0. Its effect on the road is still unknown |
| 0.6.0 preview | We upgraded a Core2 v1.1 from 0.5.0 to a development build and verified that screens, settings and pairing survived. We also tested with recorded data and simulated cars. The distributed firmware has not been installed on hardware or tested on the road |
| iPhone and Muse | pairing, voice, recordings, screens and programs made by Muse |
| Other M5Stack models | emulated only |
| The first generation of the Leaf, bigger batteries, other adapters | Untested. If you’ve already tried one, we’d appreciate [a short note about your experience](#feedback-and-contributions) |
| Other vehicles | Simulated petrol, hybrid and electric cars, including short and long addresses and loss of communication. No physical vehicle tests |
| Identifying readings | Tested with Leaf recordings with labels hidden and with simulated vehicles. Untested on a physical vehicle without a car file |
| Outside Japan | We tested English, miles, Fahrenheit and time zones on a PC and in the emulator. No field tests outside Japan |

## Try it without a car, a gadget or Muse

[Try the browser demo](https://degawa1013-gif.github.io/hanasumeter/play/?run=climb&lang=en) with no install. Developers can also test the drawing engine and car reader locally.

On Ubuntu or Debian, run `sudo apt install git gcc zlib1g-dev xxd python3-numpy python3-pil`. Each of the three tests takes a minute or two.

```sh
git clone https://github.com/degawa1013-gif/hanasumeter hanasumeter && cd hanasumeter
git clone --depth 1 --branch v1.7.19 https://github.com/DaveGamble/cJSON managed_components/espressif__cjson/cJSON      # once; building the firmware fetches it, too
components/canvas/sim/build.sh                                   # the drawing engine on your computer
cp components/hana/standard.js my.js                             # or a page of your own
python3 tools/gadget.py hana.screen '{"path": "my.js"}'          # the same answers and pictures as from the gadget
python3 test/test_car.py                                         # the reading code in a simulated Leaf ZE1
python3 test/test_othercars.py                                   # and in invented petrol, hybrid and electric cars, with hostile files
CARS=3 python3 test/test_chain.py -v                             # the whole way from a car without a file to names, and how many of them are right
```

How it is built: [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md). What was learnt on the way, in Japanese: [docs/NOTES.ja.md](docs/NOTES.ja.md).

## Feedback and contributions

Thanks for trying Hanasumeter. Even a short note like “My Leaf showed the battery level” or “I paired my phone but got stuck on the next step” can help someone with the same setup. If you’d like to share your experience, we’d be grateful to hear from you.

- **Questions, feedback and screen designs** are welcome in [Discussions](https://github.com/degawa1013-gif/hanasumeter/discussions). We’d love to see what makes your dashboard easier to read.
- **Already tried it with your hardware?** Our [compatibility form](https://github.com/degawa1013-gif/hanasumeter/issues/new?template=car.yml) helps us document what works. Knowing where you got stuck helps us improve the instructions, too.
- **Interested in contributing?** Here are [some ways to help](docs/HELP-WANTED.md) and [how to submit changes and run the tests](CONTRIBUTING.md). Small fixes to the documentation are welcome.
- **Made your own version?** The MIT licence lets you publish it with [its own installer](CONTRIBUTING.md#your-own-version). You’re welcome to share it in the [community directory](docs/VERSIONS.md).

English and Japanese are both welcome. Posts are public, so please check photos and logs for vehicle identification numbers, location data and SDK tokens before sharing. For safety concerns, please [contact us privately](SECURITY.md).

## Licence and thanks

MIT, except where a file says otherwise; other people's work is listed in [THIRD_PARTY.md](THIRD_PARTY.md). What the Leaf's numbers mean comes from the people who worked them out and published them, above all michu79, philipkocanda, OBDb, OVMS and dalathegreat, and from experiments with one patient car. Which address is what in each make: openpilot's opendbc, evDash and bigjimny.com.

Not made, endorsed or supported by Nissan, Meta or M5Stack. "Nissan", "Leaf", "Muse" and "M5Stack" belong to their owners.
