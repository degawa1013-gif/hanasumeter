# Other people's work

Everything in this folder is MIT ([LICENSE](LICENSE)) unless it says otherwise. The following keeps its own terms. The text of Apache-2.0 is in [LICENSES](LICENSES/Apache-2.0.txt).

## In this repository

| Where | What | Terms |
|---|---|---|
| `components/canvas/third_party/quickjs/` | [quickjs-ng](https://github.com/quickjs-ng/quickjs) `6ec23107805f2bec02cd06d70eceee037c6095b9` (our changes: `hana.patch`) | MIT (`LICENSE` beside it) |
| `components/canvas/third_party/stb_image.h` | [stb_image](https://github.com/nothings/stb) 2.34 | MIT or public domain (end of the file) |
| `components/canvas/fonts/fonts.bin` | 48 typefaces, emoji and icons, reduced to the characters in use, prepared, and given other names | each its own: [NOTICE-fonts.txt](components/canvas/fonts/NOTICE-fonts.txt) (mostly SIL OFL 1.1; the icons and Permanent Marker Apache-2.0; the 12-dot face M+ FONTS). **Whoever hands out the firmware hands out that text, too** |
| `components/canvas/fontpack.c`, `fontpack.h`, `fonts/*.py`, `fontopt.c`, `test/fonts/` | our own | MIT-0 |
| `components/hana/hana_font_*.c` | the letters of the standard screens, made from Noto Sans CJK JP | SIL OFL 1.1 |
| `components/hana/hana_voice.c` | sound in and out, written after the procedures in Meta's muse-gadget-sdk | Apache-2.0 |
| `components/hana/hana_sync.c`, `hana_vm.c` | our own, but for the upload to Muse's computer: written after `esp32/components/muse_apps/muse_apps_vm.c` in Meta's muse-gadget-sdk (Copyright (c) Meta Platforms, Inc. and affiliates), changed | MIT and Apache-2.0 |
| `components/hana/bmi270_config.h` | what the motion sensor BMI270 has to be fed at the start, from [BMI270_SensorAPI](https://github.com/boschsensortec/BMI270_SensorAPI) v2.86.1 (Bosch Sensortec) | BSD-3-Clause (head of the file) |
| `components/hana/hana_chips.c`, `hana_hw.c` | our own; the values and their order for waking up power and screen come from M5Stack's [M5GFX](https://github.com/m5stack/M5GFX) and [M5Unified](https://github.com/m5stack/M5Unified) 0.3.2 and Espressif's m5stack_core_2 and m5stack_core_s3 | MIT (M5Stack), Apache-2.0 (Espressif) |
| `community/src/play/acorn.js` | [acorn](https://github.com/acornjs/acorn), reads the programs in the gallery | MIT (head of the file) |
| `community/src/play/fonts/`, `community/src/fonts/` | [DSEG](https://github.com/keshikan/DSEG) 7 and 14 Classic; PixelMplus12 | SIL OFL 1.1; M+ FONTS (texts beside them) |
| `sdk-ble.patch`, `partitions.csv` | a change to muse-gadget-sdk, and its partition table | Apache-2.0 |

The original names of the typefaces (Orbitron, DSEG...) appear only in the list "asked for this name, draw with that face" and where their origin is told. None of their authors endorses this.

## Fetched when you build (not in here)

- [muse-gadget-sdk](https://github.com/meta/muse-gadget-sdk) (Apache-2.0, Meta). An SDK token is personal. By [its terms](https://gadgets.muse.ai/sdk-terms) at most 50 gadgets with your token may go to others, and none may be sold
- ESP-IDF and its parts (Apache-2.0 and others), LVGL (MIT), cJSON (MIT)

- For the gallery: typefaces from [Google Fonts](https://fonts.google.com), fetched by `community/tools/get_fonts.py`, each under the SIL OFL 1.1 or Apache-2.0 (the list lies beside them)

`tools/site.py` puts all licence texts that belong to a finished image into one file beside it.

## Facts we learnt from

Request numbers, the places of the bytes and their factors come from the public sources below. Those of the Nissan Leaf ZE1 were compared with the answers of a real one ([CAR.md](components/hana/CAR.md) marks what was checked on the car, what merely fits, and what is a guess). **Only facts were used, numbers and places. No code, table or text was copied.** Names and descriptions are this project's.

| Source | Facts used | Its terms |
|---|---|---|
| SAE J1979, as Wikipedia's "OBD-II PIDs" and many others tell it | the official numbers (`cars/standard-obd.car.tsv`): numbers, scales, units, in our own words | facts |
| [Leaf-BMS-Reverse-Engineering](https://github.com/michu79/Leaf-BMS-Reverse-Engineering) (michu79) | Nissan Leaf: how the battery computer's answers are laid out | none stated |
| [canair](https://github.com/philipkocanda/canair) by philipkocanda, its vehicle profiles | Nissan Leaf: numbers and factors of main computer, climate, dashboard...; the words are ours | code MIT, profiles [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/) |
| [OBDb Nissan-Leaf](https://github.com/OBDb/Nissan-Leaf) | the same, to compare | [CC BY-SA 4.0](https://creativecommons.org/licenses/by-sa/4.0/) |
| [OVMS v3](https://github.com/openvehicles/Open-Vehicle-Monitoring-System-3), [nissan-leaf-obd-ble](https://github.com/pbutterworth/nissan-leaf-obd-ble), [leaf_can_bus_messages](https://github.com/dalathegreat/leaf_can_bus_messages) | Nissan Leaf: to compare numbers and factors | MIT and others, none stated, GPL-3.0 |
| [opendbc](https://github.com/commaai/opendbc) (openpilot), [evDash](https://github.com/nickn17/evDash) | which address is the brakes, the steering, the airbag, a camera ... in which make (`components/hana/cars/who.tsv`) | MIT, MIT |
| [bigjimny.com](https://bigjimny.com) | the same for Suzuki | none stated |
| [vag-uds-ids](https://github.com/ConnorHowell/vag-uds-ids) (Connor Howell); two public FORScan lists (pickuptrucks.de; Livnitup's for the F-150); Miller and Valasek, "Adventures in Automotive Networks" (2013); jlwranglerforums.com, thread 82139; [pyren](https://gitlab.com/py_ren/pyren); [CanSeeNoiseGen](https://github.com/ashtorak/CanSeeNoiseGen); OBDb | the same for Volkswagen, Ford, Toyota, Jeep, Renault and Mazda (the head of `who.tsv` says which line is from where) | none stated; CanSeeNoiseGen GPL-3.0; OBDb CC BY-SA 4.0. Only addresses were used |
| The sources at the head of `test/rav4.py`: OBDb, the lists of Japanese makers of car meters, Toyota's manual | which official numbers a RAV4 gives and how its start button behaves, for the invented ones in the tests | facts; OBDb CC BY-SA 4.0 |
| Experiments with the author's Nissan Leaf ZE1 (22 to 27 December 2026) | values none of them had; corrected directions and factors | this project |

Where the lists of Japanese characters come from is told in NOTICE-fonts.txt.

"Nissan", "Leaf", "Muse" and others are trademarks of their companies. This project belongs to none of them.
