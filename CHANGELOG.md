# Changes

## 0.6.4 (2026-12-31)

**ハナスメーター 0.6.4 試用版**　[日本語の使い方](README.md) · [English guide](README.en.md)

- 更新後は、本体の上部にバージョンと接続状況を表示します。車とスマホの Muse につないで P で停車すると「Museで画面を作ろう」が開きます。
- 「話す」を押すか、画面をダブルタップして、作りたいメーターを伝えてください。以前の画面も本体に残っています。「前に作ったメーターを見せて」と頼むと呼び戻せます。
- 「標準で始める」も選べます。一度選べば、同じバージョンで電源を入れ直すたびに選ぶ必要はありません。

保存画面がある場合の更新と再起動を模擬環境で確認しました。配布ファイルの実機書き込みと実車走行は未確認です。日産リーフ ZE1 での 553 km の走行記録は 0.5.0 のものです。

**Hanasumeter 0.6.4 preview** · [Update the device](https://degawa1013-gif.github.io/hanasumeter/). The setup guide shows the installed version. After a version change, connect the car and Muse and park in P. Tap **Talk** or double-tap to create a meter or ask for a saved one. You can also choose **Use the standard meter**. Your choice carries over on restarts of the same version.

Tested with simulated upgrades and restarts. The distribution build has not been verified on hardware or on the road. The 553 km Nissan Leaf ZE1 drive used 0.5.0.

## 0.6.3 (2026-12-31)

**ハナスメーター 0.6.3 試用版**　[日本語の使い方](README.md) · [English guide](README.en.md)

- Muse の返事が届いてから、声が出るまでの待ち時間を短くしました。返事の音声が届き始めると「再生準備中」、再生が始まると「話している」と表示します。
- 語尾が切れることがあるため、通常の再生ではスピーカーに渡した最後の音が出るまで待ってから終了を知らせます。準備中も再生中も、タップで中止できます。
- 停車中のダブルタップは引き続き使えます。[書き込みページ](https://degawa1013-gif.github.io/hanasumeter/)から本体を更新してください。

通信の遅れと再生終了を模擬して確認しました。通信状況によっては、待ち時間や音の途切れが残ることがあります。配布ファイルの実機書き込みと実車走行は未確認です。日産リーフ ZE1 での 553 km の走行記録は 0.5.0 のものです。

**Hanasumeter 0.6.3 preview** · [Update the device](https://degawa1013-gif.github.io/hanasumeter/). The meter starts playing replies sooner and shows “Buffering” before “Speaking.” It allows the speaker to finish the last syllable before reporting completion. Tap to cancel in either state. Double-tap to talk while parked still works.

Tested with simulated delivery delays and playback completion. Gaps or delays can still occur. The distribution build has not been verified on hardware or on the road. The 553 km Nissan Leaf ZE1 drive used 0.5.0.

## 0.6.2 (2026-12-31)

**ハナスメーター 0.6.2 試用版**　[日本語の使い方](README.md) · [English guide](README.en.md)

- Muse が作った画面でダブルタップしても会話が始まらない問題を修正しました。[書き込みページ](https://degawa1013-gif.github.io/hanasumeter/)から本体を更新してください。画面の作り直しは不要です。
- 車とスマホの Muse をつなぎ、停車して P に入れた状態で、メーターの同じ場所を素早く2回タップします。「標準メーターに戻して」と頼めます。ダブルタップだけで画面や設定が消えることはありません。
- 「話す」ボタンや Core2 の液晶下の帯は1回で使えます。CoreS3 では下端から上にスワイプしても話せます。ダブルタップが使えるときは、通常のタップの反応に最大約0.4秒かかります。

通常の返事は、届いた音声を本体にためてから再生します。声が小さくなったときに無音を足す処理を外しました。通信が不安定なときは、話し始めるまでに数秒かかることがあります。

ダブルタップは模擬リーフで、音声の途切れ対策は模擬通信で確認しました。配布ファイルの実機書き込みと実車走行は未確認です。日産リーフ ZE1 での 553 km の走行記録は 0.5.0 のものです。

**Hanasumeter 0.6.2 preview** · [Update the device](https://degawa1013-gif.github.io/hanasumeter/) to start a conversation from an existing custom meter. Park in P, connect the car and Muse on the phone, then tap the same spot twice quickly. Ask Muse to restore the standard meter if needed. The gesture alone does not reset anything. Talk and the Core2 strip still take a single tap. On CoreS3 you can also swipe up from the bottom. A single click may take about 0.4 seconds while double-tap is available.

Spoken replies now buffer before playback, without adding silence during quiet syllables. An uneven connection can delay the first word by several seconds. Tested with a simulated Leaf and simulated gaps in audio delivery. The distribution build has not been verified on hardware or on the road. The 553 km Nissan Leaf ZE1 drive used 0.5.0.

## 0.6.1 (2026-12-31)

**ハナスメーター 0.6.1 試用版**　[日本語の使い方](README.md) · [English guide](README.en.md)

- 初回は本体で、OBD-II アダプタの検索、接続先の名前、車の応答を順番に確認できます。
- 停車中に「話す」を押して、Muse に好きな画面を頼めます。標準画面も選べます。作成済みの画面はそのまま使えます。
- [書き込みページ](https://degawa1013-gif.github.io/hanasumeter/) の動画で、PC での準備からスマホでの登録、車での初回接続まで案内します。

この版の実機への書き込みと実車走行は未確認です。日産リーフ ZE1 での 553 km の走行記録は 0.5.0 のものです。

**Hanasumeter 0.6.1 preview** · Follow the adapter search and car connection on the device. While parked, tap Talk to design your first screen with Muse, or choose the standard screen. Existing custom screens are preserved. The installer includes a video walkthrough. This build has not been verified on hardware or on the road. The 553 km Nissan Leaf ZE1 drive used 0.5.0.

## 0.6.0 (2026-12-29)

**ハナスメーター 0.6.0 試用版**　[日本語の使い方](README.md) · [English guide](README.en.md)

日産リーフ ZE1（2018 年式、40 kWh）で 553 km 走行したのは 0.5.0 です。**0.6.0 は実車未走行です。** 実機の更新、過去の記録の再解析、模擬車両での試験を行いました。ほかの車種は実車未確認です。

- Muse に話しかけて、車速や電池残量を表示する画面を作れます。
- 車が応答する標準 OBD-II の項目を自動で探します。車種ごとのファイルを読み込むこともできます。
- 0.5.0 をお使いの方は [移行手順](README.md#入れ方) を確認してください。記録の保存先は `workspace/leaf-log` から `workspace/hana-log` に変わりました。

**0.6.0 preview** · The 553 km drive used 0.5.0 in a 2018 Nissan Leaf ZE1 (40 kWh). Version 0.6.0 has not been road-tested. It has been tested on the bench, with recorded data and in simulation. No other car has been tested on the road.

If you have 0.5.0: the update loses nothing that is on the gadget (pairing, screens, programs, alerts, settings, recordings not sent yet), but some things have new names.

- Muse's commands begin with `hana.` instead of `leaf.`. Screens and programs that say `leaf.beep()` go on working
- Recordings and manuals go into `workspace/hana-log`, and `leafdata.py` is `hanadata.py`. What lies in `workspace/leaf-log` stays there. Tell Muse: "Copy everything from workspace/leaf-log into workspace/hana-log that isn't there yet." The old recordings and the sources of your screens are looked for in the new folder only. Reports that Muse writes on a schedule need the new names, too
- What the car has answered before is still known: nothing has to be tried again

Any car:

- A new gadget knows no car. First it asks for the official OBD-II values (speed, revs, coolant, fuel ...), with short and with long addresses (29 bits), and records them with their names. If there are none, it asks the one question by which it knows the car whose file is built in, a Nissan Leaf ZE1
- In a car that gives the official values but has no file, the gadget says so once, on the screen and to Muse, who then asks for make, model and year
- When nothing in the car answers although the gadget has USB power, the screen says so, and `hana.car` tells Muse what to do: either the car is off, or the device has no matching car file
- The built-in page shows what the car has. In a car with an engine that is speed, revs, coolant and fuel (or outside temperature and 12 V, where it doesn't tell those), and its bar shows the revs
- Coolant, oil and fuel are values of the gadget itself, as charge and power are: `car.coolant`, `car.oil`, `car.fuel` with their history, three columns at the end of the CSV, `hana.record` with `engine`, and an alert on a hot engine and an empty tank in every new gadget. An alert on a value the car hasn't got is refused
- Trouble codes of an engine are read in the way the law has for it (services 03 and 07), parked, after the driver's touch
- What is known about a car stands in a text file, checked line by line ([docs/CARFILE.md](https://github.com/degawa1013-gif/hanasumeter/blob/main/docs/CARFILE.md)). Two are built in, others are loaded
- `hana.car`: `load`, `back`, `learn`, `test`; `hanadata.py car`: `check`, `take`, `new`, `add`, `study`, `write`, `prove`. Muse works out what the numbers of a car without a file mean, with the driver's help, and grades every name ([NEWCAR.md](https://github.com/degawa1013-gif/hanasumeter/blob/main/components/hana/NEWCAR.md)). Sure is only what gave the right number on this car; somebody else's file starts at "probably". What is found takes the name and the place of an official number the car refuses, so `car.speed`, `car.odo` and the CSV have it. Electric cars without official numbers can be learnt, too
- `hanadata.py car add` puts a public list of a model's numbers ([OBDb](https://github.com/OBDb)) into a car file: for cars that keep no lists of their own. Muse needn't type them in any more
- What may be asked, and when, is decided by the firmware, by address and make; the table names its sources. "Parked" needs the official speed, the motion sensor and the driver's touch, in cars without an official speed the touch and ten quiet seconds. A request for a parked car goes out within half a second of a look at it, or not at all
- A car file whose words name another make than its id is refused, and the driver confirms the make on the screen. A loaded file is never written over the one in the workspace
- What a car has answered counts in that car only: gadget and adapter can move to the next one, and nobody has to think of the file. Two cars can take turns: the gadget keeps the list of the one before, and the screen says when it isn't the car of last time. The last two loaded files come back by themselves with their cars
- A computer that goes silent or stays busy is asked once more a minute later; if it has only been without power for a moment, everything goes on. Otherwise it is left alone until the car has slept, two hours at most, and the number that did it is remembered and not asked again
- Chassis numbers are recognised by their form and thrown away. A bus speed of 250 kbit/s is tried only in a parked car
- Pages run in every car: what it lacks is drawn as `--`; `car.has()`, `car.info`

The gadget itself:

- The built-in screens and alerts in English, too; miles and Fahrenheit; the clock follows the phone's time zone
- `hana.configure {"adapter": "forget"}`: another adapter without erasing the gadget
- What only you may do needs your finger on the glass: saying that the car is parked, approving a phone, touching for the microphone, setting the gadget up again. Programs can't write to the motion sensor and the touch chip, and a rehearsal writes to no part at all. `hw.provide` no longer takes `'usb'`
- An alert that comes during a talk or a question waits until it can be seen, and says how long ago it was; its tone comes at once while Muse thinks. Two come one after the other; of one program's notices only the newest; a program that sets its alert again and again no longer repeats the others
- What a computer said before it stopped answering no longer stands there as new: not on the screen, not for programs, not in `hana.status`, which names it under `not_read_any_more`. If an alert was watching it, the driver is told once
- What a program writes to Muse with `hana.ask` says at its beginning that the program wrote it; alerts of programs take no `ask_muse`, and stand beside the person's: a program can neither change nor remove those (what programs had set before 0.6.0 counts as the person's: Muse can remove it). Programs can't set the volume below 20 or the brightness below 30, and what they say with `console.warn` stands among their own words
- The drawing engine reads every argument before it touches anything: 28 places where a program could reach freed memory
- Dates and numbers follow the gadget's language and the phone's time zone when a program doesn't say otherwise
- One silent computer no longer ends a drive. No background program keeps a parked car awake
- Pages can no longer try numbers that neither the car file nor the car's own lists name
- Whoever deletes the folder at Muse and goes on using the gadget gets the manuals back after the next start; without them Muse couldn't write a page
- `build.sh` counts after every build whether the firmware and the fonts can be seen at one time, before anything is written; the manuals for Muse lie packed in the firmware. The USB tools don't start the gadget again when they open its port

What a drive of 553 km (26 December 2026, five quick charges) has taught:

- Reading goes on while Muse thinks; it rests only while a voice is on the air. Before, a fifth of the driving time wasn't read
- The adapter's odd line after the charger's long answer no longer ends the link: a setting that isn't confirmed is sent again. The list of events says what the adapter stumbled over
- After ten quiet minutes at the slow pace the gadget tries the fast one again. `hana.status` says which command an adapter refuses when the car can't be read at all
- A link lost in the middle of a talk is looked for while Muse thinks
- The climb shown on the road is carried over talks and lost links by the battery's charge counter: on the recorded drive, after two minutes in which nobody read the car, it is off by 11 m instead of 34 (10 m in the same two minutes with everything read)
- During dense recordings the other numbers still get their turn
- A loop that `draw()` or `update()` begins keeps its pace, whatever its function is called (`setTimeout(render, 100)`, `setTimeout(() => requestAnimationFrame(draw), 100)`, `this.loop.bind(this)`, an interval); before, every call from the gadget began one more, and the screen ran faster and faster. Loops with `await`, or that go on through `() => this.loop()`, still have to begin outside `draw()`
- A timer that is asked for in passing always comes. Before, the end of a warning (`setTimeout(() => { warn = false; draw(); }, 3000)`) was left out when another timer was going to draw anyway, and the screen stayed red
- `update()` is called also when a remark or a piece of text in another timer speaks of `update()`
- Battery temperature with tenths, in agreement with the car's own whole degrees over the whole range
- `hanadata.py`: energy, distance and height are carried over gaps by the battery's own charge counter; distances agree with the map to 0.1 %; `energy --heights`; a stated height error that holds in wind and cold; a shape that doesn't fit the map is refused; weak cells are judged only while the battery is evenly warm
- `hanadata.py`: talks and lost links no longer make hills, charges or consumption that aren't there. Known heights may carry a date, and the error printed is that of the climb. Every trip in its own time zone. `car prove` works with the Leaf's battery sensors
- `hanadata.py`: `trips`, `energy`, `route` and `health` say what isn't in them: the end of a drive that is still on the gadget, kilometres nobody recorded, minutes without battery or speed. What nobody measured stays empty instead of 0.0, and two cars in one folder are noticed
- In the Leaf's file corrected: `histDriveKw` and `histQuickKw` (read 20 % too low), `quickChargeAmps` (what the charger offers), `outletTarget` (no temperature), `chargerTemp`, `insulationMv`. New names: `outsideLight`, `carAhead`, `slipLampAgo`, `heatWearDays`, `wearClockDays`, `meterKwhLeft`, `histNetAh`, `accessoryAmpsLow`, `accessoryAmpsHigh`, `odoRollbacks`, `odoRollbackKm`

Around it:

- A gallery for screens, car files and wishes ([community/](https://github.com/degawa1013-gif/hanasumeter/blob/main/community/README.md)), not open yet
- What a visit to the gallery costs doesn't grow with the number of posts, and no single visitor can fill it up or push out its copies. On a computer of your own it needs Node 22.16 or newer
- The gallery's player runs the gadget's own `prelude.js`, and before posting it says what will look different in the car
- [setup.md](https://github.com/degawa1013-gif/hanasumeter/blob/main/setup.md) and [skills](https://github.com/degawa1013-gif/hanasumeter/tree/main/muse/skills) for Muse: it sets the gadget up with you, uses the gallery, and finds out with you what the numbers of your car mean
- In the sources: `components/leaf` is `components/hana`, and so are the names of its files. `tools/signals.tsv` and `tools/numbers.txt` have become `components/hana/cars/*.tsv`, `tools/signals.py` has become `tools/cars.py`

## 0.5.0 (2026-12-25)

Up to here for one car only, the Nissan Leaf ZE1.

- Reads every number the car's computers offer (about 440) in fair turns and records them raw; 139 of them are understood, with more than 250 names for programs and for Muse in them
- Trouble codes from 27 computers, read only, only in P
- `before` / `after`: finds out what an unknown number means
- Weak cells from ordinary drives, charging times, usage history
- Slope, climb, the shape of the road and where the electricity went, without GPS
- A GPS unit in the socket is found by itself: place, height above the sea, tracks for maps (GPX)
- Drives and charges kept apart, also when a fast charge lies in the middle of a drive; charge curves
- Leaves the car alone one minute after it is switched off; remembers a sleeping car across lost links
- Two to three times as many readings from the same adapter
- The whole reading code is tested in a simulated car

## 0.4.0 (2026-12-24)

- Muse writes the screens and background programs; rehearsal in twelve situations; own canvas engine, 48 fonts
- More M5Stack models (emulated), `hana.hardware`

## 0.3.0 (2026-12-22)

- Talk to Muse by touching the screen

## 0.1.0–0.2.0 (2026-12-22)

- Recorder, alerts, marks, Bluetooth-only version
