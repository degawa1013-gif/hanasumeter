# M5Stack models, and how they were checked

**Only the Core2 v1.1 has run on real hardware.** All others (Core2 v1.0, v1.3, for AWS; Tough; CoreS3, CoreS3 SE, CoreS3-Lite, StackChan) were written from M5Stack's own sources and circuit diagrams and run in an emulator. The Tough and the CoreS3 SE have no motion sensor, so they can't tell whether a car stands: in any car but a Leaf ZE1 they read the official values and nothing else. If you decide to try one of these models, please back up your device before you begin.

1. **Save what is on it:** `~/esptool/bin/python -m esptool -p PORT read-flash 0 0x1000000 ~/backup.bin` (how to get esptool: [README](../README.en.md#install)). Back again: `write-flash 0 ~/backup.bin`.
2. Install (README), with `BOARD=cores3` for the CoreS3 family. If it can't be written to, hold the reset button for about 3 seconds until the green light comes on.
3. Watch the USB console: `hana.hw: M5Stack ...: power chip 0x..` should name your model. `unknown power chip` means that it stopped without writing anything to it.
4. When a picture appears, tell Muse: "test the gadget's hardware" (8 seconds, it beeps and buzzes). Without a phone: `tools/screen.py --do hana.hardware '{"action": "test"}' --port PORT` (needs pyserial).
5. Wrong colours, upside down, touch off the mark, too quiet: Muse can correct that without new firmware ([HARDWARE.md](../components/hana/HARDWARE.md)).

If you’ve tried a board, we’d appreciate a [short note about your experience](https://github.com/degawa1013-gif/hanasumeter/issues/new?template=car.yml). The model name, power chip number and any test results can help the next person with that board, even if setup stopped halfway. Please leave personal information and keys out of public posts.

The rest of this page is in Japanese: which parts differ, why nothing is ever written to an unknown power chip, how the models were simulated, how to add one.

# 対応している M5Stack と、確かめ方

**実機で動かしたのは Core2 v1.1 だけ。** ほかは、部品のまねとエミュレーターで確かめただけで、本物にはまだ 1 度も書き込んでいない。

| 機種 | 組み方 | 確かめたところ |
|---|---|---|
| Core2 v1.1 | `BOARD=core2`（既定） | 実機（電源が切れたところからの起動・画面・タッチ・声・振動・iPhone。差し込み口は、本物のセンサーを挿さずに端子と通信だけ。車で走らせたことは [README](../README.md#本当に試したところ) に） |
| Core2（初代）、v1.3、for AWS、for AWS v1.3 | 同じ | 部品のまね、エミュレーター |
| Tough | 同じ | 部品のまね、エミュレーター。**マイクが無いので話しかけられない**（返事は鳴る）。**加速度センサーも無いので、リーフ ZE1 のほかの車では公式の値しか読まない**（止まっているかを確かめられない） |
| CoreS3、CoreS3 Lite、CoreS3 SE、StackChan | `BOARD=cores3` | 部品のまね、エミュレーター。SE は加速度センサーが無く、読める値は Tough と同じ。Lite は CoreS3 と名乗る（部品では見分けられない） |

どれかは、起動のときに部品で見分ける（製品名は聞かない）。Core2 の仲間は 1 つのファームで全部、CoreS3 の仲間も 1 つで全部動く作り。

動かない機種: Basic・Fire・StickC（タッチが無い、RAM が足りない）、M5Station（同じ電源の部品でも、つなぎ方が違う）。StopWatch と Tab5 は RAM もマイクもタッチも足りるので、画面と電源の部品を足せば載る見込み。描くしくみは 128x128〜1280x720 で試してある（`hanasim --size 466x466`）。

## 機種の違いがある場所

- [hana_chips.c](../components/hana/hana_chips.c): 見分け方と、電源の入れ方の表。**電源の部品に書くのはここだけ**
- [hana_hw.c](../components/hana/hana_hw.c): I2C と画面。画面の部品は 2 種類（ILI9342C と、2026 年から混じっている ILI9342E）あり、起動のときに本人に聞く
- [hana_motion.c](../components/hana/hana_motion.c): 加速度（MPU6886、BMI270）
- [hana_voice.c](../components/hana/hana_voice.c) の頭: 音の線。CoreS3 の仲間は、マイク（ES7210）もスピーカー（AW88298）も同じ線
- [hana_guard.c](../components/hana/hana_guard.c): Muse のプログラムが、電源の部品に書いてよいもの
- 画面の下に触れる帯が無い機種（CoreS3 の仲間、Tough）では、**下の縁から上へ払う**と話せる
- タッチの部品をファームが知らない機種では、プログラムが触れた場所を渡せば（`hw.provide('touch', …)`）、ページ送りと、画面のボタンは使える。マイクを触って開く・スマホの承認・登録のやり直し・「P で止まっている」の返事は、できない（[HARDWARE.md](../components/hana/HARDWARE.md)）

## 電源の部品で気をつけること

Core2 の仲間には、同じ I2C の番地（0x34）に、2 種類の電源の部品がある。書く場所の意味が違い、取り違えると本体が止まるか壊れる。

- AXP192 に AXP2101 の手順を書くと、`0x12 = 0` が本体そのものの電源を切る
- AXP2101 に AXP192 の手順を書くと、差し込み口の 3.3 V が 1.0 V になり、本体の電圧が決まりの外になる
- Core2 v1.1 と CoreS3 は同じ AXP2101 で番号も同じ（0x4A）だが、つなぎ方が違う。CoreS3 のアンプは 1.8 V 用で、3.3 V をかけると壊れる

だから、部品の番号を 2 回読んで同じだったときだけ手順を選び、知らない番号なら何も書かずに止まる。CoreS3 では、切り替えの部品（AW9523B）も居ることを確かめる。本体の電源のビットは、どんな読み違えをしても切らないようにしてある。

## 確かめ方

1. **部品のまね**（[test/test_boards.py](../test/test_boards.py)、数秒）: 9 機種 × 電源の状態 × 番地の中身がでたらめな 3,000 通り × ときどき返事をしない線 600 通り。本体の電圧、明かりの範囲、充電の設定、リセットの順番、アンプの電圧、5 V のぶつかり、タッチ、加速度の値まで見る。わざと間違えた手順 10 種類は、どれも見つけた
2. **書いてよい所の守り**（[test/test_guard.py](../test/test_guard.py)）: 全部の番地 × 全部の値 × 今の値
3. **エミュレーター**（[test/boards/emulate.py](../test/boards/emulate.py)）: 本物のファームをそのまま QEMU で動かす。差し替えるのは I2C・画面の SPI・I2S・Bluetooth との境目だけ

```sh
HANA_BENCH=1 HANA_EMULATE=1 PUBLIC=1 BOARD=core2 ./build.sh
HANA_BENCH=1 HANA_EMULATE=1 PUBLIC=1 BOARD=cores3 ./build.sh
QEMU=/path/to/qemu-system-xtensa test/boards/emulate.py                  # 全部。1 機種 1〜2 分
```

2026-12-24 の結果: 9 機種とも、見分け・起動・標準の画面・`hana.hardware` の点検・画面 2 枚の試しと表示・話しかける操作・30 秒の連続動作に異常なし。

**電源が切れたところからの起動**（実機の Core2 v1.1 で 7 回、全部起動）: 書き込みやリセットだけでは、電源の部品が前の設定を覚えたままなので、手順の抜けに気づけない。試験用の本体（`HANA_BENCH=1`）には、USB から送る命令が 2 つある。

- `>hana_pmu`: 電源の部品の中身を全部出す
- `>hana_cold`: 電源の部品ごと切って入れ直す（AXP2101 だけ。番地 `0x10` のビット 1。**ビット 0 は切るだけ**で、ボタンを押すまで戻らない）

起動のたびに、何も書く前の中身を `@hana_was` で出す。冷えた起動なら、`0x90`（入れる電源）が `3f` でなく、出荷のときの値（Core2 v1.1 では `0b`）になっている。

エミュレーターで分からないこと: Bluetooth、本物の音の線、本物の画面の色と向き、電池と充電の電気、熱、速さ、メモリの余り（Bluetooth の分が入っていない）。

## 実機で初めて動かすとき

1. **今のファームを丸ごと退避する**: `~/esptool/bin/python -m esptool -p ポート read-flash 0 0x1000000 ~/backup.bin`（esptool の入れ方は [README](../README.md#入れ方)）。戻すときは `write-flash 0 ~/backup.bin`
2. 組んで書く: `BOARD=cores3 ./build.sh flash ポート`
3. USB の表示に `hana.hw: M5Stack … : power chip 0x…` と機種名が出るかをご確認ください。`unknown power chip` と表示された場合は、電源チップに何も書き込まずに処理を停止しています。
4. 画面が出たら、Muse に「本体の点検をして」と頼む（`hana.hardware` の `test`、約 8 秒）。iPhone がまだなら USB から（pyserial が要る）:
   `tools/screen.py --do hana.hardware '{"action": "test"}' --port ポート`
5. 色が変、上下が逆、タッチがずれる、声が小さい、といった違いは、ファームを直さなくても Muse が直せる（[HARDWARE.md](../components/hana/HARDWARE.md)。60 秒で勝手に戻る試用つき）

お試しくださり、ありがとうございます。もしよろしければ、機種名や電源チップの番号、点検結果など、分かる範囲で[動作報告フォーム](https://github.com/degawa1013-gif/hanasumeter/issues/new?template=car.yml)から教えていただけると助かります。途中で止まった場合も、同じ機種をお使いの方の参考になります。投稿は公開されますので、個人情報や鍵は載せないようお願いします。

CoreS3 の仲間で書き込めないときは、リセットボタンを緑の光が出るまで（3 秒ほど）押すと、書き込みを待つ状態になる。

## 新しい機種を足すとき

1. 回路図と M5Stack の [M5GFX](https://github.com/m5stack/M5GFX)・[M5Unified](https://github.com/m5stack/M5Unified) で、電源の線・リセットの線・番地を調べる
2. 先に [fake_chips.c](../test/boards/fake_chips.c) に、その機種のまねと「起きてはいけないこと」を足す
3. `hana_chips.c` に手順と見分け方を足し、`test_boards.py` を通す
4. 新しい書き込み先が増えるなら `hana_guard.c` と `test_guard.py` も
5. `emulate.py` で起動させてから、実機へ

## 手順の出どころ

電源と画面の起こし方は、M5GFX 0.3.2 と M5Unified 0.3.2（MIT、M5Stack）のソースと、Espressif の m5stack_core_2・m5stack_core_s3（Apache-2.0）、それぞれの回路図と部品の説明書を読んで、ここの書き方に直したもの（2026-12-24）。加速度センサー BMI270 に送り込む中身は、Bosch Sensortec の [BMI270_SensorAPI](https://github.com/boschsensortec/BMI270_SensorAPI)（BSD-3-Clause）のもの。
