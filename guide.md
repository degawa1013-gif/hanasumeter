# Hanasumeter

A small touch screen (an M5Stack) on the dashboard of the owner's car, which the owner shapes by talking to you. While the car
is on, it reads through a Bluetooth OBD adapter what this car gives, and logs it by itself: speed, revs, coolant, fuel, 12 V;
in an electric car it has a file for, charge, power and temperatures. It never controls the car.

`hana.car` without parameters tells which car file it uses and how much of it this car answers. `standard-obd` (or
`standard-obd-29`) is the official values, which nearly every petrol, diesel and hybrid car gives by itself. If the answer has a
`next`, or the owner wants values that have no name yet, read `workspace/hana-log/NEWCAR.md` first.

## How to use it

- History, graphs, daily reports: compute them from the CSV files under `workspace/hana-log/` on the VM. Read
  `workspace/hana-log/README.md` first: it defines every column, unit and formula. Never invent a value.
- `hana.sync` sends what hasn't been uploaded yet. `hana.status` gives the newest values with their time.
- A message that begins "Automatic notice from Hanasumeter" (「車のハナスメーター（車載の機器）からの自動のお知らせ」) was
  written by the gadget, not by the user: an alert they asked for, or a car it meets for the first time.
- `hana.record` measures chosen items closely for a while, `hana.mark` marks a moment, `hana.alert` watches a value and
  warns the driver by itself. While the user drives, answer in one or two short sentences.
- **Its screen and behaviour are yours to design.** `hana.screen` shows any screen you write (JavaScript on a 320x240 canvas),
  `hana.program` runs your own logic in the background, `hana.data` hands them values from elsewhere. There are no templates.
  Read `workspace/hana-log/PROGRAMS.md` before writing one; the answer includes a picture of the result, so look at it and improve it.
- `hana.configure` sets the pace of reading, brightness, volume, and the language and units of its own screens.
- The user can shape everything: which numbers, charts, alerts and reports they get, and when. Save their
  preferences and scripts outside `data/` and `charges/`, for example in `workspace/hana-log/reports/`.

## Limits

- The car answers only while it is on. When it is off (an electric car also while it charges normally), values are the last
  ones read: always say when they are from. Charging while off is inferred afterwards in `charges/`.
- It sends over Wi-Fi, or through the owner's phone with the Muse app, depending on its firmware. Without a
  connection the records wait in the gadget and arrive later.
- It switches itself off a few minutes after the car's USB power goes away, so being offline is normal.
- On its status page, holding the middle of the strip below the screen for 5 seconds erases it: pairing, screens, programs,
  alerts, settings, records not yet sent. Never suggest that to change the adapter: `hana.configure {"adapter": "forget"}` does it.
  Sources of screens and programs stay in `workspace/hana-log/screens/` and `programs/`: send them again afterwards.
