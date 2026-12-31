# Hanasumeter

Ever bought a gauge with all the right readings and wished you could rearrange them?　[日本語](README.md)

“Put the charge up top in big digits and the battery temperature just below.”<br>
“Make just the percentage orange.”

**With Hanasumeter, just tell Muse how you want your dashboard to look.**

![Muse changes the M5Stack display one request at a time, enlarging the charge reading, adding battery temperature below it and turning only the percentage digits orange](docs/demo.en.gif)

*Example conversation while parked, using sample data. Screen edits are sped up.* [Still image](docs/demo.en.png)

Build an extra display for your 40 kWh Nissan Leaf ZE1 with an M5Stack, a Bluetooth LE OBD-II adapter and Muse on your phone.

Show just the charge on your commute. For a road trip, add battery temperature and remaining range. **No coding required.**

**[Install on Core2 →](https://degawa1013-gif.github.io/hanasumeter/?board=core2&lang=en)** · [Other models or resume](https://degawa1013-gif.github.io/hanasumeter/?lang=en)<br>[Shopping list](#what-you-need) · [Steps](#getting-started)

## What you need

**Before buying anything**, make sure you can sign in to [Muse](https://muse.ai/) on your phone and [create your own SDK token](https://gadgets.muse.ai/settings/sdk-tokens). You’ll need Chrome or Edge on Windows, macOS or Linux for installation and USB power in the car. We tested one iPhone. Android is untested. No in-car router or dedicated SIM is needed.

**The road test used a Core2 v1.1 and an unbranded adapter** that identified itself as `ELM327 v1.5` and advertised as `OBDII`. Its exact model and supplier are unknown. **The Veepeak below is an untested candidate** for this project.

| Part and retailer in Japan | Price |
| --- | ---: |
| [M5Stack Core2 v1.1 · K010-V11](https://www.marutsu.co.jp/GoodsDetail.jsp?salesGoodsCode=2776620)<br>Marutsu, limited stock. [Includes a 20 cm USB cable](https://docs.m5stack.com/en/core/Core2_v1.1) | ¥9,348 |
| [Veepeak OBDCheck BLE+](https://store.shopping.yahoo.co.jp/junostradingstore/142670457.html)<br>Shipping date listed. Quantity unknown. [Bluetooth LE specs](https://junostrading.shop/products/veepeak-obdcheck-ble-bluetooth-4-0) | ¥7,480 |
| [USB-A to C data cable, 1.5 m · 113563](https://akizukidenshi.com/catalog/g/g113563/)<br>Akizuki, in stock. Skip if you have a data cable that reaches | ¥130 |
| [Amon hook-and-loop tape S · 3951](https://www.yodobashi.com/product/100000001006585717/)<br>Yodobashi, low stock. Check [surface compatibility](https://www.amon.jp/products2/detail.php?product_code=3951) and secure retention | ¥240 |

Prices checked on December 29, 2026. This list assumes you already have a computer, a phone and USB-A power in the car. Shipping, data and service fees are extra. The four parts have not been tested together in a car.

<details>
<summary>USB-C computers, alternatives to Core2 v1.1 and existing adapters</summary>

- For a USB-C computer, see this [1 m USB-C data cable (SFE-CAB-16905, ¥1,375)](https://www.switch-science.com/products/6661). Check the car’s USB connector too.
- The newer [Core2 v1.3 (K010-V13, ¥8,129)](https://www.switch-science.com/products/11050) has only been tested in an emulator. Both products were listed in stock on the date above. [All boards](docs/BOARDS.md)
- Look for an ELM327-compatible **Bluetooth LE** adapter. Wi-Fi-only and classic Bluetooth-only models won’t work. Check the [names and BLE profiles the firmware looks for](components/hana/hana_ble.c). A product name alone cannot establish compatibility.

</details>

## Getting started

Prepare the device once on a computer. No coding is required. Already installed? Start at **2**. Already paired? Start at **3**.

[Pick a temperature graph, a power dial or a pixel sunset](https://degawa1013-gif.github.io/hanasumeter/?lang=en). The installer link and pairing QR code carry your choice to your phone. Once parked and connected, copy the prompt into Muse to create your screen.

1. **Install over USB.** Connect the M5Stack using a USB data cable. Select the model printed on its back in the [installer](https://degawa1013-gif.github.io/hanasumeter/?lang=en). This overwrites the device, so [back up anything you need](docs/DEVELOPMENT.md#install). Choose **Create a token in Muse**, copy your token, then press **Paste** in the installer. Keep the token out of chat. Confirm the overwrite, click **Choose USB port**, select the device and click **Connect** → **Start installation**.
2. **Pair your phone.** After installation and token delivery, scan the QR code on your computer for [pairing instructions](https://degawa1013-gif.github.io/hanasumeter/?lang=en#pair). Turn on Bluetooth. In Muse, open Settings → Devices → Developer mode and allow community devices. Tap **+** under Devices, choose `MuseGadget-XXXXXX` and approve on the M5Stack.
3. **Connect while parked.** Read the [safety notes](#safety) and your owner’s manual. Select P and set the parking brake. Mount the display securely, power it from the car’s USB port and plug the adapter into the 16-pin OBD-II socket below the dashboard on the driver’s side.
4. **Ask Muse to make your screen.** Press the brake, power on the Leaf and stay in P with READY on. The screen shows the OBD search, the adapter name and a check of the car. The device can restart once on first use.
5. **Make your own meter.** When the car connects, tap **Talk** once and ask Muse to show the charge in large digits with battery temperature underneath. You can also use the standard meter. On first use, stay in P for about three more minutes. No test drive is needed.

[Open the in-car guide on your phone](https://degawa1013-gif.github.io/hanasumeter/?lang=en#car) · [Data and privacy](#privacy) · [Updating from 0.5.0](docs/DEVELOPMENT.md#install) · [Feedback](#feedback-and-contributions)

<details>
<summary>Ask Muse to guide you step by step</summary>

```text
Read https://raw.githubusercontent.com/degawa1013-gif/hanasumeter/main/setup.md and help me set up the dashboard with the equipment I have. Walk me through one step at a time until charge and temperature appear while parked.
```

</details>

## Frequently asked questions

- **Can’t find the adapter?** Close other OBD apps, check adapter power and verify it supports Bluetooth LE. If you switched adapters, unplug the old one and ask Muse to forget it.
- **No display or readings?** Check USB power and the cable. If the car isn’t responding, confirm P and READY. Accessory mode alone is insufficient.
- **Where should I mount it?** Secure both the device and cable clear of your sight line, airbags, steering and pedals. If the mount won’t hold, don’t use it while driving.

## Ask Muse to change your screen

**After an update** Starting with 0.6.4, the connection guide opens when the firmware version changes. Connect the car and Muse, then park in P. On **Create with Muse**, ask for a new screen, say “Show me my saved meters,” or choose **Use the standard meter**. You only need to choose once per version.

Park in P and connect the car and Muse on your phone. **Tap the same spot on the meter twice in quick succession.** Starting with 0.6.2, this works on the [example screen](docs/examples/charge.js) and on custom screens without a Talk button. On the first-use guide or standard meter, tap **Talk** once.

To go back, ask Muse to “restore the standard meter.” You can also start a conversation by tapping the strip below the Core2 display once or swiping up from the bottom edge on CoreS3. Or ask Muse directly on your phone.

> “Show the same percentage as the car’s dash, big and centered.”<br>
> “Put battery temperature underneath. Above 40°C, turn just the temperature digits red.”

Look at the result and keep going. “Move it a little to the right.” “Make the background black.” For a spoken alert, ask “Tell me when the battery goes above 40°C.” The default alert is **above 45°C**. The standard screen’s charge reading can differ from the car’s dashboard.

## What has been tested

On long drives home in my Leaf, I kept worrying about battery heat. I built a screen that shows charge and temperature together. After parking, I can review charging power and the battery’s reported state of health (SOH).

![Peak power for the first three fast charges was 47.1, 46.8 and 31.6 kW](docs/fast-charge.en.svg)

*One Leaf running 0.5.0. These are the first three of five sessions at four sites. Charger limits and starting charge can also affect power. This trip alone cannot isolate the effect of heat.*

| What | How far |
|---|---|
| Real car: Nissan Leaf ZE1 (2018, 40 kWh, Japan), with one Core2 v1.1, one adapter, one iPhone | parked and charging: reading, trouble codes, talking, recording |
| 0.5.0 road test | Five fast charges at four sites. Readings paused during conversations with Muse, leaving gaps in 80 of the 451 driving minutes. The adapter disconnected 93 times. We changed the reading and reconnection logic in 0.6.0. Its effect on the road is still unknown |
| 0.6.4 preview | Simulated an update with saved screens, the setup guide and choosing a screen again. The distribution build has not been verified on hardware or on the road. |
| 0.6.3 preview | Tested reply startup and the end of playback in simulation. The distribution build has not been verified on hardware or on the road. |
| 0.6.2 preview | We tested double-tap to talk on custom screens with a simulated, parked Leaf. The distribution build has not been verified on hardware or on the road. |
| 0.6.1 preview | We checked the connection guide and standard meter selection with a simulated Leaf. Installation on hardware and on-road use remain unverified. |
| 0.6.0 preview | We upgraded a Core2 v1.1 from 0.5.0 to a development build and verified that screens, settings and pairing survived. We also tested with recorded data and simulated cars. The distributed firmware has not been installed on hardware or tested on the road |
| iPhone and Muse | pairing, voice, recordings, screens and programs made by Muse |
| Other listed M5Stack boards | [Board-specific results](docs/BOARDS.md). No hardware tests |
| The first generation of the Leaf, bigger batteries, other adapters | Untested. If you’ve already tried one, we’d appreciate [a short note about your experience](#feedback-and-contributions) |
| Other vehicles | Simulated petrol, hybrid and electric cars, including short and long addresses and loss of communication. No physical vehicle tests |
| Identifying readings | Tested with Leaf recordings with labels hidden and with simulated vehicles. Untested on a physical vehicle without a car file |
| Outside Japan | We tested English, miles, Fahrenheit and time zones on a PC and in the emulator. No field tests outside Japan |

The published 0.5.0 test notes report 553 km. The odometer difference was about 563 km. The reason for the discrepancy is unknown.

## Write your own screen

This example shows battery temperature in large type. When the reading is unavailable, it shows `--°C`.

```js
function draw() {
  const t = car.live && Number.isFinite(car.temp) ? Math.round(car.temp) : "--";
  ctx.fillStyle = "#091720";
  ctx.fillRect(0, 0, 320, 240);
  ctx.fillStyle = "#79e5d1";
  ctx.font = "bold 78px sans-serif";
  ctx.textAlign = "center";
  ctx.fillText(t + "°C", 160, 148);
}
```

Follow the [local test instructions](docs/DEVELOPMENT.md#try-it-without-a-car-a-gadget-or-muse) to build the renderer. Skip the line that copies the standard screen, save this example as `my.js` and run the next command.

[Screen API](components/hana/PROGRAMS.md) · [Standard display source](components/hana/standard.js)

## How it works

The device records raw responses for about 440 identifiers on the Leaf. Missing readings stay missing in the raw log. The car file identifies values such as state of health and voltages for all 96 cells. Gaps can limit what you can review.

[Reading and recording](docs/DEVELOPMENT.md#how-it-works) · [Other cars and simulation](docs/DEVELOPMENT.md#which-cars) · [More examples](docs/DEVELOPMENT.md#what-you-can-say)

## Install

For the usual setup, follow [Getting started](#getting-started). For upgrades from 0.5.0, recovery or a custom build, see [backups, flashing and updates](docs/DEVELOPMENT.md#install).

## Try it without a car, a gadget or Muse

[See a simulated Leaf drive](https://degawa1013-gif.github.io/hanasumeter/play/?run=climb&lang=en) · [Test a screen or vehicle responses locally](docs/DEVELOPMENT.md#try-it-without-a-car-a-gadget-or-muse)

## Safety

The device only reads vehicle data. It cannot change settings or clear fault codes. Check whether your vehicle manual permits external devices. Install and operate it while safely parked. Follow the car’s own instruments and warnings when driving. The adapter draws 12 V power even with the car off. Unplug it if the car will sit for several days. [Read limits and precautions](docs/DEVELOPMENT.md#safety)

## Privacy

The app sends recordings such as speed and temperature to your Muse workspace. Voice conversations also go to Muse. Logs can reveal routes even without GPS. Tell anyone else who uses the vehicle. [What gets recorded and how to delete it](docs/DEVELOPMENT.md#privacy)

## Feedback and contributions

We’d appreciate [a short report](https://github.com/degawa1013-gif/hanasumeter/issues/new?template=leaf.yml) with your car, model year and anything that got in the way. “Both readings appeared” or the step where you got stuck is enough. No extra driving is needed.

Reports are public. Please omit VINs, locations, tokens and drive logs. [Report safety issues privately](SECURITY.md). [Contributing](CONTRIBUTING.md) · [Report another vehicle](https://github.com/degawa1013-gif/hanasumeter/issues/new?template=car.yml)

## Licence and thanks

[MIT](LICENSE) unless a file states otherwise. Third-party licenses are listed in [THIRD_PARTY.md](THIRD_PARTY.md). What the Leaf's numbers mean comes from the people who worked them out and published them, above all michu79, philipkocanda, OBDb, OVMS and dalathegreat, and from experiments with one patient car. Which address is what in each make: openpilot's opendbc, evDash and bigjimny.com.

Not made, endorsed or supported by Nissan, Meta or M5Stack. "Nissan", "Leaf", "Muse" and "M5Stack" belong to their owners.

## What’s next

We’ll use feedback from Leaf owners to simplify setup and make dashboard designs easier to share. The gallery is in development. It isn't open yet. Please feel free to share your design in [Discussions](https://github.com/degawa1013-gif/hanasumeter/discussions) or [run the gallery locally](community/).
