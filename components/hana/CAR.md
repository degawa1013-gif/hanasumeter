# What the car file knows

These are the names in the file the gadget uses, not a list of what this car has answered. **Which of them this car really gives** say `python3 workspace/hana-log/hanadata.py last` (everything it has answered so far, with the newest value) and `hana.car {"names": "oilTemp,odo"}` ("this car doesn't have it").

The gadget reads **every number the car's computers offer** (15 to 50 in a car that gives only the official ones, about 440 in a Leaf), whenever nothing more urgent is due. All of it is recorded raw, so what nobody understands today can still be decoded later. How often: all numbers share about 10 readings a second. What a screen, a program or you ask for comes every 1 to 5 seconds (5 to 10 when twenty names are asked for); other values with a name every 5 to 30 seconds while they move, slower while a screen has `car.refresh` of 1 or less; whatever stands still, every 2 to 4 minutes. So a short event (a tap on the brake, a door) can fall between two readings, and a flat piece in a graph can simply mean "not looked at". To study a value that moves, let a program ask for it with `car.get` or `car.watch` during the drive.

- **Which car?** `hana.car` without parameters: the car file in use, how many of its numbers this car answers, and whether a computer is left alone. **Nothing answers, it isn't the right file, or you want to know what a number means? Read NEWCAR.md.** The file is in `cars/`; the list below is made from it.
- **In a program:** `car.get('coolantTemp')` → the newest value, a number, or a list where the table says so; `NaN` (a list: empty) until it has been read once. Calling it is enough: the gadget then keeps reading that value. `car.get(name, 30)` → `NaN` if it is older than 30 seconds. What must react at once is `car.watch` (PROGRAMS.md). A wrong name throws an error that suggests similar ones; a name of a built-in file (official numbers, Leaf) that this car doesn't have stays empty (`car.has(name)` is false). In a rehearsal set your own: `"with": {"values": {"coolantTemp": 95}}`. Values already in `car.<name>` (PROGRAMS.md) are faster: use those when they exist.
- **Right now, for your answer to the user:** `hana.car {"names": "coolantTemp, v12"}` reads them, `{"text": "temperature"}` finds names (English or Japanese words, all of them must fit).
- **Trouble codes:** `hana.car {"action": "codes"}`, about 30 seconds, car on, in P all the time. The computers its file names are asked (official numbers: only the engine's), read only. An engine answers in the official way: `confirmed` (its lamp is usually lit) and `pending` (seen, not confirmed yet); other computers `failing_now` and `stored_from_the_past`. In every car but the built-in Leaf the gadget first asks on its screen whether the car is parked, and the driver has to touch the button. Nothing can be erased with this gadget; say so if asked.
- **History:** every reading that changed is on your VM in `workspace/hana-log/logs/raw/<date>/*.csv.gz`. `python3 workspace/hana-log/hanadata.py` turns it into tables (its first lines explain how): by name, or everything that moved between two moments; for a Leaf also as a LeafSpy CSV.

`~` after a name: a source says so and it fitted the car it was tried on, or it has passed one test; say "probably". `?`: a guess. No mark: checked on a car, but not necessarily on this one; `hanadata.py car prove` checks it here (NEWCAR.md, step 7).

## Names

<!-- names -->

## An unknown number

You can find out together with the user, and it is fun. The full way, with what the statistics do for you, is NEWCAR.md. One quick question:

1. Car on, in P. `hana.car {"action": "before"}` remembers everything (up to a minute).
2. Ask the user to do one thing and keep doing it (hold the brake, switch the fan to full, open a door), then `hana.car {"action": "after"}`: it lists what changed, byte by byte, with the known names. Repeat it on and off: the right one follows every time, others drift by themselves.
3. Use an unknown number at once with `car.read(computer, request)` or `car.watch(...)`, and note what you found in `workspace/hana-log/reports/car-notes.md`. A name of its own: a `sig` line in the car file (NEWCAR.md, step 7).

`python3 hanadata.py raw` without anything else lists every request this car has answered, on which computer, how often it changed, and the names in it.

**Only what the car lists.** The gadget asks for the numbers in its car file and on the car's own lists, nothing else, and programs can't ask for others either. Once, one number too many left the charger of a Leaf answering "busy" to everything until the car had slept.

Bytes: byte 0 is the first one you get, after the echoed request. `u16` is `b[0] * 256 + b[1]`; `s16` the same, minus 65536 when it is 32768 or more; `u16l` is `b[0] + b[1] * 256`.

## Explaining trouble codes

A code is a letter (P drive, B body, C chassis, U communication), four digits and a type after the dash. "Stored from the past" means it was confirmed once and is fine now. Explain what you know, look the code up for this make and model if you can reach the internet, say so if you found nothing, and never call a past code a defect. If a red lamp is lit, say that a workshop should look at it soon.

<!-- leaf -->
# Only for the Nissan Leaf ZE1

## Good to know

- **12 V:** while the car is ready to drive, the reading is mostly the converter's (13-14.5 V), not the battery's; the battery shows itself when `car.a12` is negative or right after a door opens, and in `wake12v`. While the car is on but not READY, the 12 V lamp is lit and the battery gives a few amperes: normal.
- **What is hot?** No limits are published for motor, inverter and coolant. Mark the highest ever (`motorTempMax`, `coolantMax`, `chipTempMax`) on a gauge, and colour it red only when `turtle` is 1 or `limitCause` isn't 0. For the battery the car itself says what the heat costs: at a quick charger `chargerLimitKw` goes down (`quickChargeAmps` is only what the charger offers), and `heatWearDays` counts it.
- **Consumption:** add up volts x `battAmps` (or `car.trip`). Differences of `kwhLeft` or `gids` come out about 16 % too high, the `hist...Kwh` counters about 7 % too low, and `histDriveKw` counts what came back as if it had been used.
- **How far can it go?** The car's own `range` first, with the time of the reading. Worked out: `kwhLeft` / 1.16 x km per kWh (`car.trip`, `hanadata.py trips`); without the 1.16 it comes out 16 % too far. Cold, heating, hills and motorway shorten both: say so.
- **Speed and distance:** `speed` is the true speed; the speedometer shows more, probably 1.08 x speed + 2. For distances add up speed: every odometer here moves in whole kilometres. One turn of a wheel is about 1.95 m and 8.19 turns of the motor.
- **Cells:** a spread under 30 mV is healthy, and the car balances them all the time. Don't judge a cell by one reading or at a standstill: `hanadata.py weak` compares how far each one sags under load.
- **Lifetime or not:** `starts`, `...Hours`, `quickCharges`, `normalCharges`, `fullCharges`, the counts by temperature and by charge, `lifeAhOut` and the records (`...Max`, `...Min`) cover the car's or the battery's life. Everything that begins with `hist`, `minutesByTempSoc`, `awakeMinutesByTemp` and `...ByYear` covers only the usage history.
- **Brake pedal:** `car.watch('VCM', '221305', 0.3, b => { braking = !!(b && b[0] & 4); draw(); })` reacts at once; `car.get('brakePedal')` is enough when a few seconds don't matter, and `brakeForce` says how hard.
- **Tyre pressures:** Leafs sold in Japan have no sensors, and METER `220E25` to `220E28` stay 0 there. In other countries they should hold the pressures (front right, front left, rear right, rear left; raw x 0.25 psi, after OBDb): nobody has tried it with this gadget.
- The charger answers little while something is wrong with its diagnosis. The brake, steering and shifter computers are read only while parked in P.

## Comparing with other cars

`soh` compares well: it is the car's own number. LeafSpy's Hx is `hx`; the battery's own scale reads 2.4 % higher. The car makes the weakest cell look worse on purpose: add 4.4 to `weakCellSoh` before you compare it with `soh`. The usage history can be cleared by a workshop, so look at `histMinutes` first. Counts of charges say little about wear; `cycleWear` and `calendarWear` are what the car itself blames.

## Trouble codes of the drive

If P0Axx, P31xx or P33xx codes are failing now, a dealer should look at it soon.

Sources: [Leaf-BMS-Reverse-Engineering](https://github.com/michu79/Leaf-BMS-Reverse-Engineering) (the battery computer), [canair, nissan-leaf-ze1-ev](https://github.com/philipkocanda/canair), [OBDb Nissan-Leaf](https://github.com/OBDb/Nissan-Leaf), [OVMS v3](https://github.com/openvehicles/Open-Vehicle-Monitoring-System-3), [nissan-leaf-obd-ble](https://github.com/pbutterworth/nissan-leaf-obd-ble), [leaf_can_bus_messages](https://github.com/dalathegreat/leaf_can_bus_messages), and experiments with the author's car.
<!-- /leaf -->
