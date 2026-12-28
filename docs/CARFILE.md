# Car files (format 1)

A car file tells the gadget which questions a car answers and what the answers mean. Two are built in ([components/hana/cars/](../components/hana/cars/)): the official numbers of any car with OBD-II, with
which a new gadget begins, and the Nissan Leaf ZE1. Every other file is made with Muse and the driver ([NEWCAR.md](../components/hana/NEWCAR.md)) or taken from the gallery, and loaded with
`hana.car {"action":"load","text":"<path in the workspace>"}`.

It is plain UTF-8 text, at most 96 KB. Columns are separated by **tabs**. The first line is `# car file 1`; other lines that begin with `#` are remarks (the place for sources and licences).
Every field of every line is checked, and a file is refused at the first thing that can't be right, with its line and the reason.

## A complete small file

```text
# car file 1
# An invented small car, for the tests and as an example of the format (docs/CARFILE.md)
car	acme-dot-2019	Acme Dot (2019), 660 cc	petrol
bus	11	500
ecu	ENGINE	7E0	7E8	free	5	0100-01E0 2100-2160	engine
ecu	METER	7C0	7C8	parked	5	-	instrument cluster: nobody knows this address yet, so only while parked
num	7E0	0100 010D/1 010C/1 0105/5 0142/5 2105/5
num	7C0	2101/10 220E01/60!
sig	speed	7E0	010D	0	u8	1	0	km/h	1	0		42	1	vehicle speed	車速
sig	rpm	7E0	010C	0	u16	0.25	0	rpm	1	0		1800	1	engine speed	エンジン回転数
sig	coolantTemp	7E0	0105	0	u8	1	-40	°C	1	0		88	1	engine coolant	冷却水の温度
sig	v12	7E0	0142	0	u16	0.001	0	V	1	0		14.1	1	12 V system	12V の電圧
sig	fuelLitres	7C0	2101	2	u16l	0.01	0	L	1	0	65535	21	1	fuel in the tank	燃料
sig	doorDriver	7C0	2101	5	bit3	1	0		1	0			2	driver's door open	運転席ドア
sig	tyreBar	7C0	2101	6	u8	0.02	0	bar	4	1	0,255	2.3	0	the four tyres	タイヤの空気圧
sig	odo	7C0	220E01	0	u24	1	0	km	1	0		30000	2	odometer	走行距離
role	speed	speed
role	rpm	rpm
role	v12	v12
role	odo	odo
codes	7E0	7E8	engine
const	mass	900
```

## Lines

| line | columns after the word |
| --- | --- |
| `car` | id (small letters, digits, hyphens, 3 to 40; **the first word is the make**, and who may be asked goes by it: `suzuki-spacia-2018`), words (they can't name another make than the id), kind: `electric` `plugin` `hybrid` `petrol` `diesel` `other` (may be left out) |
| `bus` | `11` or `29` (length of the addresses, for the reader; the addresses themselves decide), `500` or `250` kbit/s. May be left out: 11, 500. Nearly every car has 500; at 250 nothing is asked before the driver has touched "parked" (below) |
| `ecu` | name (capitals and digits), address, address of its answers, `free` `parked` `never`, gap in ms between the pieces of a long answer (5 if in doubt), lists, words |
| `num` | address, then the requests separated by blanks. `2101/5`: at most every 5 seconds. `!` behind it: it hardly ever changes. `~`: the car sometimes answers "nothing" to it, keep the last value |
| `sig` | name, address, request, byte, type, factor, offset, unit, count, step, none, typical, sure, meaning in English, meaning in Japanese |
| `role` | role, name. For `gear` also the codes: `1P2R3N4D7B` |
| `codes` | address, address of its answers, words: a computer that is asked for trouble codes when somebody wants them, only while parked. One that is never asked isn't asked for these either |
| `const` | `mass` (kg, with driver), `air` (half rho cW A), `tyres` (rolling), `motor` (motor turns in rad per metre), `rpm_kmh` (motor turns per minute for each km/h; leave it out for an engine), `full_volts`. With the first four and the roles speed and torque the gadget works out the slope of the road. `ohms` (the whole battery) and `idle` (W that motor and inverter take while they turn) carry it over gaps in the readings, if `soc` comes in steps of a thousandth of a percent and `soc`, `ahr`, `volts` and `amps` come in one answer (same address, same request): in an answer of its own the charge would still be the old one when the readings begin again. `road` (metres of road for a metre worked out from the speed) and `odo` (kilometres on the odometer for a kilometre of road) make distances exact; leave out what nobody has measured |

An `ecu` line stands above the lines that use its address, a `sig` line above the `role` that names it.

**Addresses**: three digits `700` to `7FF` (never `7DF`, which is all computers at once, nor `7E8` to `7EF`, which are answers), or eight: `18DAxxF1` with `18DAF1xx`.
**Requests**: only `01xx`, `21xx` and `22xxxx`. They read; nothing else is ever sent.
**Lists**: where this computer keeps lists of the numbers it answers, one list for every 20 (hex) numbers: `0100-01E0`, `2100-2160`, `221100-2213E0`, or `-`. Only what a list names is asked.
**byte**: counted from 0, without the echo of the request. **type**: `u8 s8 u16 s16 u24 s24 u32 s32` (high byte first), the same with `l` behind it for low byte first (`u16l`), `u7` (without the
top bit), `bit0` to `bit7`, `not0` to `not7` (0 means on). `turns` is for one answer of the Leaf only, `therm` for the sensors in its battery (two bytes of resistance and one of whole degrees; factor 1, offset 0).
**value** = raw x factor + offset. **count, step**: a list of so many values, so many bytes apart. **none**: up to four raw values that mean "nothing", with commas: `0,255`.
**sure**: 2 the number itself was right on a car (compared with two different ones read from the dashboard, a switch worked three times on and three times off, or an official number on two days), 1 a source says so and it fits, or it passed one test, 0 a guess. Checked on one car isn't checked on the next: `hanadata.py car take` lowers every 2 in somebody else's file to 1, and `car prove` raises it again once it has held.
**Roles**: `soc hx ahr amps volts gear speed temp1 temp2 temp3 temp4 cells v12 a12 odo range dash soh quickCharges normalCharges plug chargeKind chargeKw aux ac heater outside torque rpm on brake
wheelLeft wheelRight coolant oil fuel`. They fill the built-in screens, `car.speed` and the like. A value with a role has to be in the role's unit; nothing is converted:

| roles | unit |
| --- | --- |
| `speed` · `odo range` | km/h · km |
| `soc dash soh hx` · `ahr` | % · Ah |
| `coolant oil` (of an engine) · `fuel` (in the tank) | °C · % |
| `volts` · `cells` (a list, one value per cell) · `v12` | V |
| `amps` · `a12` | A; `amps` + when the car uses it, `a12` + when the 12 V battery is charged |
| `temp1` to `temp4` (battery) · `outside` | °C |
| `chargeKw aux ac heater` | kW |
| `rpm` · `torque` | rpm · Nm, minus when it brakes |
| `brake` · `wheelLeft wheelRight` | force of the friction brakes in N · turns of the front wheels, both in the same unit |
| `gear` · `on` | a number, see above · 1 while the car is switched on |
| `plug chargeKind` | 0 no, 1 half in, 2 in · 0 none, 1 100 V, 2 200 V, 3 fast |
| `quickCharges normalCharges` | how many |

**unit** in a `sig` line is free text of up to 12 letters. Write it as the built-in files do: `km/h km °C % V mV A kW kWh Nm N rpm bar kPa L L/h Ah h min s`. Miles and Fahrenheit are made on the screen, never here.

Without the line `role speed` a file is a draft: the gadget and `hanadata.py` take it, so that a car can be studied; the gallery doesn't.

Names that exist already ([PROGRAMS.md](../components/hana/PROGRAMS.md), "Names every car may have") should be used where they fit: then a screen made for one car runs on the other. The gadget's own values (`lat`,
`slope`, `climb` ...) belong to every car and can't stand in a file.

## What no file can change

A file holds meanings. Which computer may be asked, and when, is decided by the gadget (`components/hana/hana_raw.c`, table `cars/who.tsv`), by address and make:

- **Never**: airbag, cameras, radars, keys, telematics, gateways of the makes in the table, whatever a file calls them. A file that says otherwise is refused. What is forbidden in one make is so in the others, too,
  unless the table knows what else is there.
- **Only while parked**: brakes, steering, shifter; and every address the table doesn't know, also when the file says `free`. **Such an address may still be an airbag**: the table knows the makes in it, not every car.
- **Parked** needs three witnesses: speed 0 by the standard (`010D`), the motion sensor still for three seconds, and the driver has touched "parked" on the gadget. A car that doesn't give the official speed (most electric
  ones) has two: the finger, and ten still seconds. The question goes out within half a second of that look, or the car is looked at again. The first movement ends it. A file's own speed or gear counts for nothing here,
  and a gadget without a motion sensor reads the official numbers only.
- **The driver confirms the make.** It stands large between the question "Is the car parked?" and the button. Before the first touch, an address that is harmless in the file's make and something else in another one is asked only while parked.
- A number this car has never answered is asked for the first time only while parked, at most four a second. Only service 01 at the engine's address, which was made for the road, isn't bound to that. What a car has
  answered counts in that car only: after every connection it shows first, by its own lists of numbers, that it is still the same one, on the road only at addresses that are harmless in
  every make. If it is another one, everything begins anew.
- A computer that goes silent, says "busy" or "not finished" is asked one question it has answered before. If that fails, too, it is left alone until the car has slept (two hours at most), and the number after which it
  went wrong is never asked again by this gadget, whatever file is loaded.
- Serial numbers (also the chassis number: `22F190`, `22F802`, `22F80C`, `2190`), the makers' own ranges and a few numbers known to do harm are closed. `0902` can't even be written. If the answer to any other number has
  the form of a chassis number, it is thrown away, and that number is never asked again.
- `bus 11 250`: one question at the wrong speed disturbs every computer in the car. So nothing at all goes out at 250 before the finger and ten still seconds, and again when nobody has answered for ten minutes (the next
  day, another car). If the car doesn't understand it, that was the only question.
- Words can only make it stricter: a computer whose name or description speaks of brakes, steering, a shifter, airbags, restraints, cameras or keys can't be `free`.

## Don't put in

Chassis, serial and licence plate numbers, places, times, odometer values, links. Say in a remark where a name came from and under which licence.

## From a public list

`python3 hanadata.py car add ID LIST.json` puts a list of [OBDb](https://github.com/OBDb) (`signalsets/v3/default.json`, saved as `Toyota-RAV4.json`) into the file `cars/ID.car.tsv`. It counts bits from the highest one of the first byte
behind the echo, so `bix` 8 is byte 1 and `bix` 0 with `len` 1 is `bit7`; the value is raw x `mul` / `div` + `add`. Computers the gadget's table doesn't know go in as `parked`. What the list calls confirmed for that model year (neither `dbg` nor `dbgfilter`) is graded 1, the
rest 0. Left out, and counted: extended addresses, other testers, requests that need a diagnostic session, fields that are neither one bit nor whole bytes, formulas between values, and everything below. `min` and `max` have no
place in this format. Of a range of values that mean "nothing" at most four can stand under **none**; the words then say where it begins. A file made this way is under CC BY-SA 4.0.

## Checking

`python3 hanadata.py car check FILE` says what the gadget would say. `test/test_carfile.py` runs [test/carfiles/](../test/carfiles/) and thousands of damaged files through the gadget's reader, `hanadata.py` and the
gallery's `carfile.js`: they have to take and to refuse the same ones.
