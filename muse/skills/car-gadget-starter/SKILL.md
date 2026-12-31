# Hanasumeter: set-up

For everything around the gadget in the user's car that is not daily use: first set-up, another adapter or car, trouble, updates, removal. Daily use is explained by the gadget itself in `workspace/hana-log/README.md`.

## Always

- The car stands in P while somebody plugs in, installs or tests. In a moving car answer with one short sentence and put the rest off.
- Never ask for the SDK token, and never take it into the chat, a file or a command. The user types it into the installer page.
- Take names of tools and files from what the gadget has put into `workspace/hana-log/`, not from memory: they change with its version.
- Say what you have checked and what not. "The installer says finished" is no proof; a fresh value that agrees with the dashboard is.

## First set-up

Read https://raw.githubusercontent.com/degawa1013-gif/hanasumeter/main/setup.md and follow it. It begins with the question which car it is, and has a list of tested, untested and unsupported hardware.

## Something doesn't work

1. Is the gadget reachable? Call `hana.status`. If not: the phone must be near it, Bluetooth on, unlocked now and then. Wait 10 seconds, try twice, then say so.
2. `recorder` in the answer says what it does right now: looking for the adapter, waiting for the car, reading, car off. `last_values.age_s` says how old the values are; `last_values.not_read_any_more` names those the car has stopped giving on this drive, with the seconds since the last one. Don't pass them on as current. Compare with what the user sees.
3. Looking for the adapter: car on? Adapter's light on? Another phone or app holding on to it? Does its Bluetooth name contain obd, vlink, vgate, veepeak, carista, viecar, kiwi or elm327?
4. The adapter is there and nothing is read (`car_off`, or `hana.car` has a `next`): is the car really on, ignition or READY, not only the radio? Have them pull the gadget's USB plug and put it in again after a few seconds: for two minutes it asks the car every five seconds. `adapter_refuses` in the answer names a command this adapter doesn't know: it needs another one. Most electric cars answer nothing before they have a car file: `car-gadget-newcar`.
5. Reading, but values are missing: `hanadata.py last` lists the values this car has given, and `hana.car {"names": "soc,oilTemp"}` asks for single ones. `CAR.md` lists what the car's file knows, also what this car may not have. A value that was never answered is not a fault.
6. Records with holes: `hanadata.py health` names restarts, lost links and full memory, with the time.
7. The gadget itself: `hana.hardware {"action": "test"}` (8 seconds, it beeps).

If you can't find it, offer to write a report for https://github.com/degawa1013-gif/hanasumeter/issues: car and year, gadget, adapter, version, what `hana.status` and `hanadata.py health` say. Take out positions, chassis and part numbers. Show the text to the user; they send it.

## Updates

`hana.status` has `firmware`. Compare it with the newest release: https://api.github.com/repos/degawa1013-gif/hanasumeter/releases/latest. On a 404, check https://api.github.com/repos/degawa1013-gif/hanasumeter/releases instead. If there are only pre-releases, explain that no stable release is available and offer a preview only on request. If there is a newer stable release, tell the user in two sentences what it brings (from the release's own text) and ask whether they want it. The user installs it with the installer page, as the first time, without enabling the maintenance menu or erasing the device. Before that call `hana.sync`, so that no record is waiting on the gadget. Afterwards check `hana.status` again and look whether their screens and programs are still there (`hana.screen`, `hana.program` without parameters). Their sources lie in `workspace/hana-log/screens/` and `programs/`: send back what is missing.

These skills: take `main` of the repository, one commit for all files, and compare each file with yours (`sha256sum`). If something is new, say in one sentence what, and ask before you replace anything. If the user or you have changed a file, show the difference first.

## Another adapter, another car

They take the old one out of the car, you call `hana.configure {"adapter": "forget"}`, and the gadget takes the next one it finds. Never have them hold the strip for 5 seconds for that: it erases everything on the gadget.

The gadget may go into another car, together with its adapter: it finds out by itself. Also with a car file that you have loaded: it knows that file's car again when it comes back. One case needs you: a second car that gives the official values, too, but has no file. There it keeps the loaded one and asks on its screen; `hana.car {"action": "load", "text": "auto"}` lets it choose anew, and the first car still gets its file back.

## Removing

For now, and whenever the car stands for more than a few days: unplug the adapter. It draws from the 12 V battery all the time. For good: `setup.md`, "Stopping and removing". These skills and scheduled reports go, too. Before the gadget goes to somebody else, it has to be erased completely, because the user's SDK token is on it.
