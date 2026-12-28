# ご協力いただける方へ / Contributing

ハナスメーターを試してくださり、ありがとうございます。もしよければ、使ってみて気づいたことを日本語か英語でお聞かせください。「この機種で動いた」「この手順で止まった」という短いご報告も、同じ機器を使う方の助けになります。

Thank you for trying Hanasumeter. If you’d like to share your experience, a short note about what worked or where you got stuck helps others using the same equipment. Japanese and English are both welcome.

| こんなとき / What you’d like to do | 投稿先・手順 / Where to go |
|---|---|
| 質問したい / Ask a question | [Discussions · Q&A](https://github.com/degawa1013-gif/hanasumeter/discussions/categories/q-a) |
| 作った画面や車種別のファイル、自分の版を紹介したい / Share a screen, car file or your own version | [Discussions · Show and tell](https://github.com/degawa1013-gif/hanasumeter/discussions/categories/show-and-tell) |
| 動作結果や不具合を伝えたい / Report compatibility or a bug | [Issues](https://github.com/degawa1013-gif/hanasumeter/issues) |
| 修正や機能追加を提案したい / Suggest a code change | プルリクエスト（小さな変更も歓迎します） / Pull requests, including small fixes |
| 自分用に改造して配布したい / Share a modified version | [専用の書き込みページを作る手順 / Your own version and installer](#your-own-version) |
| ほかの参加方法を知りたい / Explore more ways to help | [お使いの機器別の例 / Examples by device](docs/HELP-WANTED.md) |

[確認済みの組み合わせ](README.md#本当に試したところ)以外の情報もありがたいです。車ならメーカー・車種・年式と、分かる範囲で試した結果を添えていただけると助かります。安全な場所に停車してから Muse に「`hana.car` の答えを見せて」と頼むこともできます。**公開する前に、位置情報、車台番号、部品番号、SDK トークン、`hana_` で始まる鍵は取り除いてください。** 安全に関わる問題は[非公開の窓口](https://github.com/degawa1013-gif/hanasumeter/security/advisories/new)へお願いします。

If your equipment isn’t on the [tested list](README.en.md#what-has-been-tested), a report is especially helpful. For cars, the make, model, year and whatever you observed are useful. Once safely parked, you can also ask Muse to call `hana.car` without parameters and show the result. **Remove locations, VINs, part numbers, SDK tokens and keys starting with `hana_` before posting.** Please [report safety issues privately](https://github.com/degawa1013-gif/hanasumeter/security/advisories/new).

コードを提案する場合は、フォークしたリポジトリでブランチを作り、`git push` 後にプルリクエストを開きます。テストは自動で実行されます。初回は GitHub が管理者に実行の承認を求めることがあります。

For code changes, fork the repository, create a branch, push it with `git push` and open a pull request. Tests run automatically and report failures. GitHub may ask a maintainer to approve the first run.

## Found out what a number means?

It belongs into the car's file, and that needs no change of the firmware: a file is made, tried and shared with Muse ([NEWCAR.md](components/hana/NEWCAR.md)), one for each model. If you’d like to share your file while the gallery is in development, [Show and Tell](https://github.com/degawa1013-gif/hanasumeter/discussions/categories/show-and-tell) is open to work in progress. `python3 components/hana/hanadata.py car check FILE` says whether it is right. Which computers of a make are brakes, airbags or cameras belongs into [cars/who.tsv](components/hana/cars/who.tsv), with a source.

Only the two files that are built in, [any car with the official numbers](components/hana/cars/standard-obd.car.tsv) and [the Nissan Leaf ZE1](components/hana/cars/nissan-leaf-ze1.car.tsv), change by pull request:

1. Add a `sig` line: name, address, request, byte, type, factor, offset, unit... ([docs/CARFILE.md](docs/CARFILE.md)). Set `sure` to 2 only if you checked it on a car, 1 if a source and your car agree, 0 for a guess, and say in the pull request how you know.
2. `python3 tools/cars.py` writes it into the firmware; Muse's list of names comes from the same file.
3. `python3 community/tools/build.py && python3 community/tools/make_leaf_car.py`: the web player of the gallery takes its names from there, too.

Only facts (numbers, scales), in your own words: no text, tables or code copied from service manuals or projects under other licences.

## Finding your way

[docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): which file does what, who runs when, how much memory there is, and what cost us days.

The gallery is a project of its own in the same repository: [community/README.md](community/README.md) says how it is built, tested and run.

## Rules that don't bend

- The gadget only reads. No pull request that writes to a car, clears codes or controls anything will be merged, also not as an option.
- Brakes, steering and shifter: only while the car is parked, checked right before asking. Airbag, driver assistance and keys: never. In a proven car (`hana_pack()->proven`) only their trouble codes, in P. Every change to `hana_main.c`, `hana_collect.c`, `hana_elm.c`, `hana_raw.c`, `hana_decode.c` or `hana_pack.c` has to pass `test/test_car.py` and `test/test_othercars.py`, and a new situation needs a new scene there.
- A car file holds meanings. What may be asked, and when, is never decided by one.
- An update loses nothing that is on somebody's gadget. `test/test_update.py` starts the new version on storage that 0.5.0 has written.
- No new requests by trying numbers one after another on a car. Take them from the car's support maps.
- What is private stays private: see `hana_raw_refuse()`.

## Tests

Everything runs on a PC. On Ubuntu or Debian: `sudo apt install git gcc zlib1g-dev xxd rsync python3-numpy python3-pil`; Python 3.10 or newer, and Node 22.16 or newer for the gallery's part of `test_carfile.py`. Then, once, the first two commands under [Try it without a car](README.en.md#try-it-without-a-car-a-gadget-or-muse): cJSON and the drawing engine. **Without cJSON most tests are skipped, and `OK (skipped=40)` looks like success.**

```sh
for t in test/test_*.py; do echo "== $t"; python3 $t || break; done      # all of them: about twenty minutes
```

| Test | What it is about |
|---|---|
| `test/test_car.py` | the real reading code in a simulated car, with a clock that runs fast: drive-off while codes are being read, a sleeping car, lost links, odd adapters, hours of motorway. `HOURS=10`, `SEEDS=20`. `Link`: the same with the gadget's own Bluetooth code on a stand-in for the radio (`test/car/radio/`). `Muse`: the same with the code that sends to Muse, against a folder in the place of Muse's computer (`test/car/muse/`) |
| `test/test_elm.py`, `test_all.py`, `test_csv.py`, `test_store.py`, `test_rules.py`, `test_trend.py` | the adapter's protocol, the order of reading, files, alerts, history |
| `test/test_othercars.py`, `test_carfile.py`, `test_carlist.py`, `test_chain.py` | cars nobody has told the gadget about: invented petrol, hybrid and electric ones, hostile files and careless drivers; one file, the same verdict in the gadget, in `hanadata.py` and in the gallery; an invented public list that becomes a car file (`car add`); from an unknown car to names, beginning with the file that `car new` writes, every number compared with what the car really did (`CARS=12`, `-v`; `CARS=220` takes half an hour). `SEEDS=30`: random days with one gadget in two cars |
| `test/test_evening.py`, `test_check_drive.py` | one evening with one gadget in two cars, a Leaf ZE1 and an invented petrol RAV4, and what stands on the screen meanwhile; `tools/check_drive.py`, which tells from the recordings whether a drive went well |
| `test/test_update.py`, `test_world.py`, `test_build.py` | an update keeps everything; time zones, English, miles; what `build.sh` hands to ESP-IDF |
| `test/test_hanadata.py`, `test_hill.py`, `test_gps.py` | what becomes of the recordings: tables, weak cells, charges, climbs, energy; the sentences of a satellite receiver |
| `test/test_prog.py`, `test_page.py`, `test_canvas.py` | programs from Muse: versions, rehearsals, crashes; the whole gadget as the driver has it before them (class `Whole`); 156 programs that mean harm, 5,400 arguments that change what is just being drawn, and the drawing compared with Chrome (`test_canvas.py` builds its own simulator with memory checks and takes two minutes) |
| `test/test_boards.py`, `test_guard.py`, `test/boards/emulate.py` | power chips and boards nobody here owns: simulated parts, and the real firmware in QEMU |
| `test/test_hear.py`, `test_loud.py` | when somebody has finished speaking, and the loudness of the answer |
| `test/test_register.py` | what the gadget tells Muse about its commands: 8,190 bytes at most, or it never registers. Hardly any are left. It needs a firmware that has been built (`PUBLIC=1 ./build.sh`); on GitHub firmware.yml runs it |
| `test/test_export.py` | what `tools/export.sh` lets through to the public, and `tools/mine.sh` for a version of your own |

After a change of `components/canvas/prelude.js`, `fontpack.c`, `canvas_font.c`, the fonts or `hana_car.c` run `python3 community/tools/build.py`: the gallery's player is made of them. `community/test/player.mjs` compares it with the gadget's engine (it needs the simulator and Playwright).

On GitHub all of these run for every push and pull request, and when the firmware has changed, [firmware.yml](.github/workflows/firmware.yml) builds it and starts it in the emulator, alone and in an invented petrol car.

The libraries a build takes are fixed in `dependencies.lock.*`. Whoever raises one commits the new file, after the emulator has run.

With a gadget on the desk, `test/device/fake_obd.py` turns a Linux PC (python3-dbus, python3-gi) into an adapter with a Leaf ZE1 behind it (`>hana_fake=1` on the gadget's USB console; nothing read this way is kept).

## Style

Short words in code and comments; say why, not what. Many comments are still in Japanese: translate the ones you touch. A comment that states a measurement says where it was measured.

## Your own version

The licence is MIT: change what you like, for whatever you like, and publish it under your name. Nobody here has to agree. GitHub does the building:

1. **Fork** this repository. Then switch the workflows on, in the tab *Actions* of your copy: GitHub leaves them off in forks.
2. `tools/mine.sh you/your-project`: README, set-up and skills then lead people, and their Muse, to your version instead of back to this one.
3. Once, in the *Settings* of your copy:
   - *General → Features*: tick *Issues* and *Discussions*. GitHub leaves both off in a fork, and your texts send people there.
   - *Pages → Source: GitHub Actions*.
   - *Environments → github-pages → Deployment branches and tags → Add rule*, type *Tag*, name `v*`: otherwise a tag may not put the page online.
   - *Advanced Security → Private vulnerability reporting*: on. SECURITY.md sends people there.
4. Give it a number: `HANA_VERSION` in [hana.h](components/hana/include/hana.h), for example `0.6.0-anna.1` (31 letters at most), and a heading `## 0.6.0-anna.1` in [CHANGELOG.md](CHANGELOG.md) with a few words on what is different.
5. `git commit -am "0.6.0-anna.1" && git tag v0.6.0-anna.1 && git push origin main v0.6.0-anna.1`. A quarter of an hour later your installer page is at `https://you.github.io/your-project/`, and a release waits as a draft: read it, publish it.
6. Install it onto your own gadget from that page before you tell others.
7. Add a line to [docs/VERSIONS.md](docs/VERSIONS.md) here, by pull request: that is how people find it.

**What has to stay:** [LICENSE](LICENSE) with its copyright line, [THIRD_PARTY.md](THIRD_PARTY.md), and the notices in the files.
**What people need to know:** the car, gadget and adapter you have tried it on, at the top of your README. If your version sends a car anything but reading requests, or asks more of it while it moves, say so in the first line.
**Tokens:** the workflow builds without one, and everybody enters their own on the page. Never publish an image you have built with yours.
**What is new here:** merge the main branch of the original (its address stands in [docs/VERSIONS.md](docs/VERSIONS.md)), keep your own number in `hana.h` and both headings in CHANGELOG.md, run `tools/mine.sh` once more, because new texts come with the original's address, then commit and push. (GitHub's button *Sync fork* stops at these two files.) A gadget keeps its pages and recordings when it changes from one version to the other as long as `partitions.csv` and the forms of the stored files stay; `test/test_update.py` tells.

## Making a release

1. Everything under *Tests* passes, and `test/boards/emulate.py` on all nine boards (`HANA_BENCH=1 HANA_EMULATE=1 PUBLIC=1 ./build.sh`, once more with `BOARD=cores3`), also with `--car` (an invented petrol car on an emulated adapter).
2. `HANA_VERSION` in [hana.h](components/hana/include/hana.h) and [CHANGELOG.md](CHANGELOG.md).
3. `PUBLIC=1 ./build.sh` and the same with `BOARD=cores3`: images without a token.
4. `python3 tools/site.py OUT --name NAME --repo URL`: the installer page with the images and all licences. It refuses an image with a token in it. `python3 -m http.server -d OUT`, and install onto a real gadget from it.
5. A tag like `v0.6.0`: GitHub builds the same once more, puts the page onto GitHub Pages and prepares the release as a draft. What has to be set up once stands at the top of [release.yml](.github/workflows/release.yml). Look whether the page answers before you publish the release.

The sources come from a private folder through `REPO=https://github.com/you/project GALLERY=screens.example.org tools/export.sh OUT`. It stops when something looks private, when a kind of file turns up that nobody has looked at, or when an address is missing. As long as there is no gallery, leave GALLERY out: the texts then say that it isn't open yet.
