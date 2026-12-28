# How it is built

For people who want to change something. Many comments in the code are still in Japanese; this page tells you where things are and why, so that a translator can do the rest.

## From the car to Muse

```
OBD adapter ──BLE──> hana_ble ─> hana_elm ─> hana_main (what a screen needs)  ─> hana_csv ─> hana_store ─> hana_sync ──BLE, phone──> Muse: data/
                                     │                                                          ▲
                                     └─────> hana_collect + hana_all (everything else) ─────────┘ raw, gzip                           logs/raw/
                                                        │
               car file (hana_pack: names) ─> hana_car ─> programs (hana_prog, components/canvas) ─> screen, sound, alerts
```

1. `hana_main.c` runs a loop as long as the adapter is connected. Each round reads what changes fast, as far as this car has it (speed, revs or power, gear), and whatever the shown screen asks for, and writes a line of CSV every few seconds.
2. What is left of the round belongs to `hana_all.c`. It keeps the last answer of every number this car gives (15 to 50 official ones; about 440 in a Leaf ZE1) and decides which one is asked next. Three queues share the time so that none can starve another: numbers somebody is watching, numbers in a hurry (never read yet, or everything is wanted at once), and the ordinary round. Quiet numbers are asked less and less often, down to once in a few minutes; restless ones more often.
3. `hana_collect.c` turns that into questions, and answers that changed into lines of the raw record. Every five minutes a part is closed, compressed and queued.
4. `hana_store.c` is a queue of files in 4 MB of flash. Nothing is deleted before Muse has it. When the storage is full the oldest raw parts go first, CSV last.
5. `hana_sync.c` sends the queue through the phone, one file at a time, and keeps Muse's manuals (`README.md`, `PROGRAMS.md`, `CAR.md`, `NEWCAR.md`, `hanadata.py`, `hanacar.py`...) and the built-in car files up to date. They are embedded in the firmware from this folder. A loaded car file came from the workspace: the driver's own may stand there under the same id, so it is never written over, only put there if it is missing.

Muse talks back with commands (`hana.screen`, `hana.car`, `hana.alert`...). They are declared in `integration/hana_control.inc`; all of them together have to stay under 8190 bytes, which `test/test_register.py` counts.

## Who runs when

Nearly everything of ours runs on core 1; core 0 belongs to Bluetooth and the SDK.

| Task | Priority | Does |
|---|---|---|
| `hana_ear` | 12 | microphone, one block every 20 ms |
| `hana_talk` | 6 | a conversation: recording, noise, end of speech, the answer |
| `hana_read` | 5 | the adapter and the car. The only one that asks the car anything |
| `hana_sync`, `hana_beep` | 4 | sending; sounds |
| `hana_house`, `hana_desk` | 3 | power, clock, settings, compressing; slow work for programs |
| `hana_ui` | 2 | touch, the standard screens (LVGL), motion sensor, satellite receiver |
| `hana_draw` | 1 | JavaScript and drawing. Everything else may interrupt it, so a bad program can only make the picture slow |

While a voice is on the air (somebody speaks, or the answer sounds), the adapter link rests, because voice needs the radio (`hana_ble_talk_drop`, `io_yield`). While Muse is thinking, reading goes on, and a link that was lost during the talk, or that Muse's question needs, is looked for.

## The car file

What is known about a car is text, one file per model ([CARFILE.md](CARFILE.md)). `cars/standard-obd.car.tsv` (the official numbers of any car) and `cars/nissan-leaf-ze1.car.tsv` are built in (`tools/cars.py` turns them into `hana_cars.inc`), others are loaded.

- `hana_pack.c` reads one: every field of every line is checked, the whole file is refused at the first thing that can't be right, with the line and the reason. `hanadata.py` and the gallery check the same (`test/test_carfile.py` runs 95 files and thousands of damaged ones through all of them). The result, one block of external RAM, never changes while the gadget runs, so everybody may point into it.
- `hana_garage.c` decides which one is used: the one the gadget has found out itself ("auto"), one that Muse has loaded, or the one before. A new gadget begins with the official numbers. If nothing answers, `another_kind()` in `hana_main.c` asks for them at the long address, too, and then puts the one question by which a car with a built-in file is known (the Leaf: `2101` at `79B`, 51 bytes). The two last loaded ones are in the flash with a checksum, each with the one question its car is known by (`hana_home_t`): so the gadget goes back to that file when it comes back to that car, whether nobody has answered until then (`another_kind()`) or the official numbers do (`whose_car()`). A change means a restart (`hana_restart()`), which saves everything first.
- Screens and the recorder don't know requests, they know roles (speed, charge, 12 V ...): `hana_decode.c`, `hana_group()`. For the Leaf's file that gives the same requests in the same order as before there were car files.
- Every car proves itself first: on the road it is asked for the official numbers, and otherwise only for what it has answered before. The exception is a *proven* car (`hana_pack()->proven`): its file is built in, and the numbers in it have been tried on a real one for days. So far that is the Leaf ZE1. What a car has answered is kept in one list per file (`numbers.txt`, `num-*.txt`).
- When a car has no file, the gadget says so (`hana_main.c`). If it gives the official numbers, `first_meeting()` tells driver and Muse once for each car that there may be more; eight cars are remembered by how their own lists look (NVS `met`). If it answers nothing (`hana_nobody()`, after everything has been asked twice), it looks from outside like a car that is switched off, so the screen and `hana.car` name both possibilities.

## What may be asked of the car

One gate, in layers. A file can only make it stricter. A change here needs a new scene in `test/car/scenes.c`, `test/test_car.py` or `test/test_othercars.py`.

- `hana_wire()` in `hana_decode.c`: makes a request out of checked hex digits, or nothing at all. Only services 0x01, 0x21 and 0x22, only addresses of single computers, no private or dangerous number (`hana_closed()`). `hana_elm.c` writes a question to the adapter in one place, from the numbers this function gave. The exceptions are three constants that read trouble codes: `1902FF`, and at the engine's official addresses `03` and `07`.
- `hana_raw.c`: which computers are asked always, only while parked, or never, by address and make (`cars/who.tsv` becomes `hana_who.inc`). Unlisted addresses are queried only while parked. The make is only what the file says until the driver has touched the button under its name (`hana_garage_name()`, `hana_garage_make_sure()`): so long the strictest rule of all makes holds.
- `may()` in `hana_collect.c`: when. Every question of everybody (the round, a page, Muse) passes here on its way out and gets one of three answers: yes, not now, or only if the car stands (`HANA_MAY_PARKED`): a guarded or unknown computer, a number this very car hasn't answered.
- `standing()` in `hana_elm.c` takes the third kind. It looks at the car and then asks, and `send_out()` compares the age of that look directly before the bytes leave, and the radio's waiting loop once more: after half a second it is too late, and the car is looked at again. In between an answer may have been lost, or an adapter set up afresh, which takes seconds.
- The look: `parked_now()` in `hana_main.c`. Its witnesses are the official speed, the motion sensor and the driver's finger on the screen: what a file calls the speed or the gear counts for nothing here. Only in a proven car it goes by gear and speed, asked from the car.
- `hana_all_due()`: a number this car has never answered is offered only while parked, except for the standard ones, which are asked only if the car's own list names them. `hana_collect_unlisted()`: a page may ask for nothing that neither the file nor a list names.
- `hana_all_meet()`: a list belongs to a car, not to a file. After every connection the car answers its own lists of numbers first (`0100`, `2100` ...). A car without the official ones shows up to three others, on the road only at addresses that are harmless in every make. If they look different, it is another car (`hana_all_forget()`). Until they have been seen, only what every car may be asked goes out on the road, and in a proven car what the recorder needs for its first line.
- The fuse (`hana_doubt_t`, `said()` in `hana_collect.c`): after silence, "busy" or "not finished" a computer must answer a question it has answered before. If it doesn't, it is left alone until the car has slept, also across a restart (NVS `alone`), for two hours at most, and the question before that is never asked again (`hana_all_blame()`, NVS `never`). One that has never said a word is not ill, only absent (`HANA_ABSENT`), and what was silent before anything at all had answered counts as not asked: the car was off.
- `hana_collect_bus_open()`: a file may claim another bus speed. Until somebody has answered at it, every question is one for a car that stands.

## Programs from Muse

`hana_prog.c` takes a program, checks its syntax, and runs it in a *rehearsal*: a second JavaScript world with sample values, in twelve situations (`hana_car.c`), while the current screen goes on. Muse gets the pictures, the errors with line numbers, and hints about text that is cut off or overlaps. Only then does the program go live. If a live program hangs, eats memory or crashes the gadget, the standard screen comes back, and after a crash the saved programs aren't started again.

`components/canvas/` holds the drawing: `canvas2d.c` (state, paths), `canvas_paint.c` (the spans), `canvas_font.c` and `fontpack.c` (48 fonts, rendered from outlines), `canvas_js.c` and `prelude.js` (what JavaScript sees), `third_party/quickjs`. The gallery's player runs the same `prelude.js` in the browser. It has no hardware in it: `components/canvas/sim/build.sh` makes `hanasim`, which gives the same pictures on a PC, and `test/canvas/` compares them with Chrome's.

## The files in `components/hana/`

| | |
|---|---|
| Car | `hana_ble` adapter link · `hana_elm` ELM327 dialogue, ISO-TP · `hana_decode` the values the recorder itself uses · `hana_all`, `hana_collect` everything else · `hana_raw` what is allowed · `hana_pack` reads a car file · `hana_garage` which one is in use · `cars/` the built-in ones, and the table of who may be asked |
| Road | `hana_motion` acceleration and turning · `hana_hill` slope and climb · `hana_nmea`, `hana_gps` a satellite receiver in the socket |
| Record | `hana_csv` · `hana_store` · `hana_sync` · `hana_trend` history for charts · `hana_rules` alerts · `hanadata.py` what Muse does with the recordings · `hanacar.py` finds out what the numbers of an unknown car mean |
| Programs | `hana_prog` · `hana_car` what `car.*` returns · `hana_vm` files and questions to Muse · `standard.js` the built-in screens, rewritten as an example |
| Talking | `hana_voice` · `hana_hear` noise and end of speech · `hana_loud` a loud voice from a small speaker |
| Hardware | `hana_chips` which board is this, power (the only place that writes to a power chip) · `hana_hw` I2C, screen · `hana_board` battery, clock, touch · `hana_pins` sockets · `hana_guard`, `hana_tune` what Muse may examine and correct |

Files that say "ハードに依存しない" have no hardware in them. They are plain C, and the tests compile them on a PC.

## Memory

The ESP32 of a Core2 has 8 MB of external RAM, 4 of them mapped, and it is slow for small things. What counts is **internal RAM: about 25 KB are free while the phone is connected, 16 to 20 at the worst moment.** Bluetooth stops working when it runs out. So: buffers go to PSRAM (`heap_caps_malloc(..., MALLOC_CAP_SPIRAM)`), a task that writes to flash needs its stack in internal RAM, and every new task is a decision. The serial console of a bench build tells: `>hana_tasks`, `>hana_heap`.

Flash: 4 MB for the firmware, 4 MB for the fonts (in the slot that would hold a second firmware), 4 MB for recordings and programs. An ESP32 (Core2, Tough) sees only 4 MB of its flash as constants at one time, in 64 windows of 64 KB: the fonts take 40 of them, the firmware's own texts, tables and pictures have to do with the rest. `build.sh` counts them after every build (`tools/room.py`), and the manuals for Muse lie packed (`tools/pack.py`). Without room for the fonts the gadget would record as ever and show none of Muse's pages.

## Things that cost us days

- An ELM327 waits after every answer in case more comes. Append the number of expected frames to the request (`22121A1`) and it returns at once. Some clones choke on that; the code finds out once per connection.
- The connection interval decides the speed: 50 ms gives 4 answers a second, 15 ms gives 11. After three links that break within a minute it goes back to 50.
- Comparing queues by "how many times overdue" lets restless numbers win for ever. That is why there are three queues.
- A car that is switched off still answers for about a minute, and falls asleep even if you keep asking. Then nothing wakes it from the OBD socket, also not while it is charging. The 12 V line shows neither.
- A sleeping phone lets the gadget through only now and then. Uploads wait, sometimes for half an hour.
- The ROM's deflate needs 6.5 KB of stack.
- `esp_restart()` leaves the power chip as it is. Test cold starts by cutting its power (`>hana_cold`).
- One odd line from the adapter after a long answer is no reason to drop the link: repeating the setting is enough. On one day 151 of 171 lost links came from that.
- A look at the car and the question after it are two things. Between them an answer can get lost (4 s), an adapter restart in the middle (6 s), a talk begin (90 s), and the driver leave. So the age of the look is compared where the bytes go out, nowhere earlier.
- Silence has four meanings: this number doesn't exist, this computer doesn't exist, the question has done harm, or the car sleeps. Which one it was shows only when something else answers afterwards. Most electric cars have nobody at `7E0`: for a day "the engine is silent" meant "the car is off".
- Words lie, addresses don't. A draft let a car file say which computer is harmless and what is the gear: with the brake switch named as the gear, the brakes were asked at 67 km/h (in the simulator). Who may be asked is decided by address, and "parked" by witnesses no file can touch.
- A name that fits one drive perfectly may be wrong: a constant beside a moving byte, the filtered twin of the speed, a counter that happens to have the pace of the odometer. `hanacar.py` calls a name sure only when the number itself was right on this car: against two different numbers the driver read aloud, a switch worked three times, or an official number on two days. A test of it has to compare numbers, not places: 16 of 19 "sure" odometers once stood at the right place and were wrong.

## Adding something

- **A value of a car, or a car that has no file yet:** [CARFILE.md](CARFILE.md), [CONTRIBUTING.md](../CONTRIBUTING.md). How Muse does it with a driver: [NEWCAR.md](../components/hana/NEWCAR.md).
- **A command for Muse:** declare it in `hana_control.inc` (nearly all of the 8190 bytes are used), answer it in `command()` in `hana_main.c` or, if it takes long, on the desk task (`hana_prog.c`). Two doors lead there: `hana_command_of_muse()` for a person who asks, `hana_command()` for a program on the gadget, which must not keep a parked car awake. Explain it in `README_vm.md`: that is what Muse reads.
- **A board:** a list of steps in `hana_chips.c` and a line in `test/test_boards.py`; see [BOARDS.md](BOARDS.md). Never write to a power chip you haven't identified.
- **What is at an address, in some make:** `cars/who.tsv`, with a public source for it, then `python3 tools/cars.py`. Loosening one ("free") needs somebody who has read it on the road for hours. Forbidding one ("never") forbids it in the other makes, too; if something useful is known to be there in one of them, write `here`.
