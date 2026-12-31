// SPDX-License-Identifier: MIT
// ESP Web Tools 10.4.0 exposes the loader just before its first connect.
// Use the same paired line changes as esptool's Unix tight reset on CH9102.
// A gap between releasing EN and asserting IO0 can start the installed app.
const sleep = ms => new Promise(resolve => setTimeout(resolve, ms));
const skipReopen = new WeakSet();

function prepare(port, loader, log) {
  const info = port.getInfo();
  if (info.usbVendorId !== 0x1a86 || info.usbProductId !== 0x55d4) return;
  const classic = loader?.resetConstructors?.classicReset;
  if (!classic || loader.transport?.device !== port) return;
  const pair = (dataTerminalReady, requestToSend) => port.setSignals({dataTerminalReady, requestToSend});
  // Keep the SDK's slower, separate-signal attempt in the original retry cycle.
  loader.serialOptions = {...loader.serialOptions, bufferSize: 8192};
  loader.resetConstructors.classicReset = (transport, delay) => {
    const normal = classic(transport, delay);
    if (delay !== 50) return normal;
    return {async reset() {
      log("Core2 CH9102: paired reset");
      try {
        await pair(false, false);
        await pair(true, true);
        await pair(false, true);
        await sleep(100);
        await pair(true, false);
        await sleep(delay);
        await pair(false, false);
        await transport.setDTR(false);
      } catch {
        log("Core2 CH9102: falling back to separate signals");
        return normal.reset();
      }
      // Record only the ROM boot mode. Never copy serial data into the log here.
      const bytes = transport.peek?.();
      if (bytes instanceof Uint8Array) {
        const mode = /boot:(0x[0-9a-f]{1,2})\b/i.exec(new TextDecoder().decode(bytes.subarray(0, 512)));
        if (mode) log("Core2 boot mode " + mode[1]);
      }
    }};
  };
}

// On error the pinned dialog schedules a port.open after 100 ms, even while
// esptool is still resetting and closing the port. Return to the page instead.
// Never intercept an open requested through the user's port picker.
export function skipErrorReopen(port, picked) {
  return skipReopen.delete(port) && !picked;
}

export function installState(run, state, loader, lang, log) {
  if (state.state === "initializing" && state.details?.done === false) {
    if (run.board.board === "core2") prepare(run.port, loader, log);
    return;
  }
  if (state.state !== "error") return;
  const {dialog, port} = run;
  if (!dialog.hanaGuided && state.details?.error !== "failed_initialize") return;
  if (!dialog._renderInstall || !dialog._closeDialog) return;
  run.failed = true;
  skipReopen.add(port);
  const ja = lang === "ja";
  const core2 = run.board.board === "core2";
  const name = core2 ? "Core2" : "CoreS3";
  const tr = (jp, en) => ja ? jp : en;
  const content = document.createElement("div");
  content.slot = "content";
  let title = tr("書き込みを完了できませんでした", "Installation did not finish");
  switch (state.details?.error) {
    case "failed_initialize":
      title = tr(name + "と通信できませんでした", "Could not connect to " + name);
      content.textContent = core2 ?
        tr("「設定に戻る」を選び、Core2底面のリセットボタン（RST）を一度押して、もう一度USBポートを選んでください。",
           "Return to setup, press RST on the bottom of the Core2 once, then select the USB port again.") :
        tr("「設定に戻る」を選び、底面のリセットボタンを緑のランプが点くまで押して離し、もう一度USBポートを選んでください。",
           "Return to setup, hold the bottom reset button until the green light comes on, release it and select the USB port again.");
      break;
    case "not_supported":
      title = tr("選んだ機種と本体が一致しません", "Device mismatch");
      content.textContent = tr("書き込まずに停止しました。本体の裏面を見て機種とUSBポートを選び直してください。",
        "Nothing was written. Check the label on the back, then select the matching model and port.");
      break;
    case "failed_firmware_download":
      content.textContent = tr("必要なファイルを取得できませんでした。ネット接続を確認してもう一度お試しください。",
        "Could not download the files. Check your internet connection and try again.");
      break;
    default:
      content.textContent = run.writeStarted ?
        tr("書き込みが途中で止まりました。USB接続を確認し、同じ機種でもう一度書き込んでください。",
           "Writing stopped partway through. Check the USB cable and reinstall for the same model.") :
        tr("書き込む前に停止しました。機種と本体の容量を確認してください。",
           "Stopped before writing. Check the device model and flash capacity.");
  }
  const actions = document.createElement("div");
  actions.slot = "actions";
  function button(label, click) {
    const b = document.createElement("ew-text-button");
    b.textContent = label;
    b.addEventListener("click", click);
    actions.append(b);
  }
  button(ja ? "ログを保存" : "Save log", () => document.getElementById("save-log").click());
  button(ja ? "設定に戻る" : "Return to setup", () => dialog._closeDialog());
  dialog._renderInstall = () => [title, [content, actions], false];
}
