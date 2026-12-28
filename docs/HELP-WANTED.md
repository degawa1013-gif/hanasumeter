# 使ってみた感想をお寄せいただける方へ

**日本語** · [English](#english)

ハナスメーターを試してくださり、ありがとうございます。もしよければ、「この機種で動いた」「ここで止まった」といった一言を [Issue](https://github.com/degawa1013-gif/hanasumeter/issues) でお聞かせください。同じ機器を使う方の判断材料になり、こちらでもどの手順を見直すとよいかが分かります。

[動作を確認した組み合わせ](../README.md#本当に試したところ)はまだ限られています。下の項目は、どんな情報が参考になるかをまとめたものです。お手元の機器で、すでに分かっていることだけで十分です。報告のために機器を買ったり、改めて走行したりする必要はありません。

**操作や確認は、安全な場所に停車してからお願いします。** Issue は公開されます。写真や回答から位置情報、車台番号、部品番号、SDK トークン、`hana_` で始まる鍵を除いてください。車や人の安全に関わる問題は、[非公開の窓口](https://github.com/degawa1013-gif/hanasumeter/security/advisories/new)へお願いします。

## お使いの機器で気づいたこと

| お使いのもの | たとえば、こんな情報が参考になります |
|---|---|
| Android スマホ | ペアリングできたか、アプリをバックグラウンドにしてもつながるか、1 時間後も記録が届いたか。これまでに試したスマホは iPhone 1 台です。 |
| 別の Bluetooth LE 対応 ELM327 アダプタ | 検出できたか、応答があったか。`hana.status` の `adapter_refuses` には受け付けなかったコマンドが出ます。[対象の語](../README.md#要るもの)を含まない名前の機器には接続を試みないため、製品の Bluetooth 名も参考になります。 |
| 2008 年頃以降のガソリン車・ディーゼル車・ハイブリッド車 | 1 分以内に車速と回転数が出たか、水温・燃料・外気温が車の表示と合うか。Muse に `hana.car` を頼むと、標準の項目がいくつ読めるかも分かります。 |
| 電気自動車 | 標準の値が読めたか、「車が答えない」と表示されたか。メーカー・車種・年式が分かると、同じ車の方の参考になります。 |
| 日本仕様の 40 kWh の ZE1 以外の日産リーフ | 車種を自動認識したか。認識しなければ、Muse から `hana.car {"action":"load","text":"leaf"}` で内蔵ファイルを選べます。停車して P のまま 3 分後に `hana.car` で読めた項目数や、残量・出力・温度が車の表示と合うかも参考になります。 |
| 別の M5Stack（Core2 v1.3、v1.0、AWS、Tough、CoreS3、SE、Lite、StackChan） | 起動や表示ができたか、マイクのある機種なら声を拾えたか。書き込み前には[機種別の注意](BOARDS.md)と、現在の内容のバックアップをお願いします。 |
| M5Stack 用 GPS、または NMEA 対応の受信機 | 検出できたか、位置が合っていたか、高度の値が落ち着いたか。緯度・経度は不要です。これまでの確認は模擬試験のみです。 |
| タイヤ空気圧センサーのある海外仕様のリーフ ZE1 | `743 220E25` から `220E28` がタイヤ空気圧に対応しているか。 |

## もう少し調べてみたい方へ

事前の連絡は不要です。何人かで同じ作業をしそうなときは、Issue に「調べています」と一言あると重複を避けられます。

- **車種ごとのファイル**　[Muse と一緒に作る手順](../components/hana/NEWCAR.md)では、ふだんの走行 2 回分の記録を使います。「みんなの画面」が公開されるまでは、途中までのファイルも [Discussions](https://github.com/degawa1013-gif/hanasumeter/discussions/categories/show-and-tell) で共有できます。
- **値の意味**　リーフの内蔵ファイルでも、約 440 項目のうち約 300 項目は意味が分かっていません。停車中に機能を切り替えた前後を、`hana.car` の `before` と `after` で比べられます。
- **車載コンピューターの一覧**　[who.tsv](../components/hana/cars/who.tsv) にはエアバッグ、ブレーキ、ステアリングなどのアドレスと出典があります。不明な機器に問い合わせるのは停車中だけです。出典のある 1 行が、停車中でもエアバッグへの問い合わせを避ける助けになります。
- **電池のセル**　これまでに試した車では、弱いセルは見つかりませんでした。整備工場で弱いセルが見つかった場合、`hanadata.py weak` の結果と一致したかが参考になります。
- **市街地の標高差**　車重と空気抵抗が分かる車では、GPS がなくても登った高さを推定できます。リーフで高速道路を走ったときに 1 回だけ地図と比べました。発進と停止の多い市街地で、実際の標高差にどのくらい近いかは未確認です。
- **言語や開発環境**　本体の画面と通知（`components/hana` の `T("...", "...")`）、「みんなの画面」、スキルは現在日英に対応しています。ほかの言語への翻訳や、macOS・Windows でビルドした際の手順の違いも歓迎します。

## コードに関心のある方へ

- 変更した箇所に日本語のコメントがあれば、英訳もあると海外の方が読みやすくなります。
- アダプタは Bluetooth 名で選んでいます。既知のサービスを提供する機器から探す場合も、他の方の機器に影響を与えない工夫が必要です。
- 250 kbit/s の車では、現在は運転者が画面に触れてからその速度を試します。先に受信だけする方法（`ATCSM1`、`ATMA`）は、対応する車とアダプタでの検証が必要です。
- Wi-Fi 版（`TRANSPORT=wifi`）はビルドできますが、0.6.0 での動作は未確認です。
- 描画部分は 128×128 から 1280×720 まで試しています。M5Stack StopWatch と Tab5 の電源・画面制御は `hana_chips.c` と `hana_hw.c` に未実装です。
- 「みんなの画面」は Cloudflare のローカル環境で試しています。アクセスが多いときの実際の運用費は未確認です。

変更を提案する際は、[車両の安全とデータ保護のルール](../CONTRIBUTING.md#rules-that-dont-bend)をご確認ください。

## English

Thank you for trying Hanasumeter. If you’d like to [open an issue](https://github.com/degawa1013-gif/hanasumeter/issues), even a short note about what worked or where you got stuck helps others decide whether their equipment will work. It also helps us improve the setup instructions. Here’s [what we’ve tested](../README.en.md#what-has-been-tested).

There’s no need to buy equipment or make a special trip. Please use the controls and check the display only when safely parked. Issues are public. Remove locations, VINs, part numbers, SDK tokens and keys starting with `hana_` from photos and text. For problems that could put people or vehicles at risk, please [report privately](https://github.com/degawa1013-gif/hanasumeter/security/advisories/new).

### What did you notice?

| Equipment | A detail you may already know |
|---|---|
| Android phone | Did pairing work? Could the app reach the gadget in the background? Did recordings still arrive after an hour? So far we’ve tried one iPhone. |
| Another Bluetooth LE ELM327 adapter | Was it detected? Did it respond? The `adapter_refuses` field in `hana.status` lists rejected commands. The gadget only tries names containing [certain words](../README.en.md#what-you-need), so the adapter’s Bluetooth name helps. |
| Petrol, diesel or hybrid car from around 2008 onwards | Did speed and revs appear within a minute? Did coolant, fuel and outside temperature match the dashboard? Muse can call `hana.car` to count the standard parameters that responded. |
| Electric car | Did it return standard values or display “No answer from the car”? The make, model and year help other owners interpret the result. |
| Nissan Leaf other than the Japanese 40 kWh ZE1 | Did it recognise the car automatically? If needed, Muse can load the built-in file with `hana.car {"action":"load","text":"leaf"}`. After three minutes parked in P, `hana.car` shows how many parameters responded. Did charge, power and temperature match the dashboard? |
| Another M5Stack (Core2 v1.3, v1.0, AWS, Tough, CoreS3, SE, Lite, StackChan) | Did it start and draw the screen? If it has a microphone, did it pick up your voice? Please [check the board notes](BOARDS.md) and back up your device before flashing. |
| M5Stack GPS unit or another NMEA receiver | Was it detected? Was the position accurate, and did the altitude settle? Please omit coordinates. We’ve only tried simulated receivers. |
| Leaf ZE1 with tyre pressure sensors, sold outside Japan | Do `743 220E25` through `220E28` report tyre pressures? |

### If you’d like to investigate further

No permission is needed to get started. A short issue about what you’re looking into can save someone else from duplicating the work.

- **Car files.** [The guide](../components/hana/NEWCAR.md) covers a model at a time with Muse and two ordinary drives. Until the gallery opens, you can share work in progress in [Discussions](https://github.com/degawa1013-gif/hanasumeter/discussions/categories/show-and-tell).
- **Individual readings.** About 300 of the Leaf’s 440 recorded parameters are still unidentified. The `before` and `after` options in `hana.car` show what changes when you operate a switch while parked.
- **Vehicle computers.** [who.tsv](../components/hana/cars/who.tsv) lists addresses and sources for airbags, brakes and steering by make. Unknown computers are queried only while parked. A sourced entry helps us avoid querying an airbag even then.
- **Battery cells.** The car tested had no weak cells. If a workshop found one in yours, did `hanadata.py weak` flag the same cell?
- **Elevation.** For cars with weight and drag in their file, the GPS-free climb estimate has been compared with a map on one long motorway drive in a Leaf. How did it compare with known elevations in stop-and-go traffic?
- **Languages and builds.** The gadget’s screens and alerts (the `T("...", "...")` strings in `components/hana`), gallery and skills are available in English and Japanese. Translations or notes on building with macOS or Windows are welcome.

### For developers

- English translations of Japanese comments in the code you touch help more people follow along.
- Adapter selection currently relies on Bluetooth names. Detecting known services would need to avoid disturbing other people’s devices.
- For 250 kbit/s cars the gadget waits for a tap before trying that speed. Listening first (`ATCSM1`, `ATMA`) still needs testing with a suitable car and adapter.
- The Wi-Fi build (`TRANSPORT=wifi`) compiles. We haven’t run it on 0.6.0.
- The drawing engine has been tested from 128×128 to 1280×720. M5Stack StopWatch and Tab5 still need power and display support in `hana_chips.c` and `hana_hw.c`.
- The gallery has run locally in Cloudflare’s runtime. Costs on a busy live account are still unknown.

Please review the [safety and data protection rules](../CONTRIBUTING.md#rules-that-dont-bend) before proposing code changes.
