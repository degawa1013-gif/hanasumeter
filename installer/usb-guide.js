// SPDX-License-Identifier: MIT
// Present one confirmation in the page language. ESP Web Tools 10.4.0 and
// the Muse SDK still own the loader, flash size guard, read-back and token.
const $ = id => document.getElementById(id);
const node = (tag, text, slot) => {
  const el = document.createElement(tag);
  if (slot) el.slot = slot;
  el.textContent = text;
  return el;
};
const action = (label, fn) => {
  const button = node("ew-text-button", label);
  button.addEventListener("click", fn);
  return button;
};

export const maintenance = () => $("skip-token").checked && $("maintenance").checked && $("token-saved").hidden;

function guideDialog(dialog, model, lang, log) {
  const tr = (ja, en) => lang === "ja" ? ja : en;
  const name = model === "core2" ? "Core2" : "CoreS3";
  const chip = model === "core2" ? "ESP32" : "ESP32-S3";
  const back = () => dialog._closeDialog();
  const renderInstall = dialog._renderInstall.bind(dialog);
  const progress = dialog._renderProgress.bind(dialog);
  dialog.hanaGuided = true;
  dialog._renderProgress = (label, value) =>
    progress(label === "Connecting" ? tr("USBに接続中…", "Connecting to USB…") : label, value);
  dialog._renderError = error => {
    const text = error === "Disconnected"
      ? tr("USB接続が切れました。ケーブルを確認してから、もう一度接続してください。", "USB disconnected. Check the cable and reconnect.")
      : tr("本体と書き込み用ファイルを確認できませんでした。USB接続とネット接続を確認してください。", "Check the USB cable and internet connection, then try again.");
    const actions = node("div", "", "actions");
    actions.append(action(tr("ログを保存", "Save log"), () => $("save-log").click()),
                   action(tr("設定に戻る", "Return to setup"), back));
    return [tr("接続を確認してください", "Check your connection"), [node("div", text, "content"), actions], false];
  };
  dialog._renderDashboardNoImprov = () => {
    const manifest = dialog._manifest;
    if (!manifest?.builds?.some(b => b.chipFamily === chip) || !manifest.min_flash_bytes) {
      log("unexpected installer manifest");
      return dialog._renderError();
    }
    const title = tr(name + " に書き込みますか？", "Install on " + name + "?");
    const content = node("div", tr(
      "本体のアプリをハナスメーター " + manifest.version + " に入れ替えます。完了までUSBケーブルを抜かないでください。",
      "This will replace the app on your device with Hanasumeter " + manifest.version + ". Keep the USB cable connected until setup finishes."
    ), "content");
    const actions = node("div", "", "actions");
    const confirm = action(tr("書き込みを開始", "Start installation"), async () => {
      if (dialog._state !== "DASHBOARD" || !dialog.isConnected || !$("consent").checked ||
          $("board").value !== model || dialog._manifest !== manifest) return;
      // No full erase in the guided path. This also invokes the SDK's
      // beforeInstall check and waits for the version reader to stop.
      dialog._startInstall(false);
      try {
        await dialog._confirmInstall();
      } catch (e) {
        log("could not start installer: " + e.name);
        dialog._error = "Disconnected";
        dialog._state = "ERROR";
      }
    });
    actions.append(action(tr("キャンセル", "Cancel"), back), confirm);
    return [title, [content, actions], false];
  };
  dialog._renderInstall = () => {
    const state = dialog._installState;
    if (state?.state === "error" || (state?.state === "finished" && dialog._client !== undefined)) {
      return renderInstall();
    }
    const pct = state?.state === "writing" ? state.details.percentage : undefined;
    const text = state?.state === "finished" ? tr("本体を再起動しています…", "Restarting the device…")
      : pct !== undefined ? tr("書き込み中 ", "Installing ") + pct + "%"
      : state?.state === "preparing" ? tr("ファイルを準備しています…", "Preparing files…")
      : tr("本体と通信しています…", "Connecting to the device…");
    return [tr(name + " に書き込み中", "Installing on " + name), progress(text, pct), false];
  };
}

export function installUsbGuide(language, log) {
  const button = $("install-activate");
  // Handle cancel and busy ports inline, instead of the vendor's English
  // alert. The SDK's wrapped requestPort/open retain the selection lock.
  button.addEventListener("click", async event => {
    if (maintenance()) return;
    event.preventDefault();
    event.stopPropagation();
    if (button.disabled || !$("consent").checked) return;
    const model = $("board").value;
    const manifest = $("install").getAttribute("manifest");
    if (!["core2", "cores3"].includes(model) || manifest !== "firmware/" + model + "/manifest.json") return;
    const help = reason => document.dispatchEvent(new CustomEvent("hana-usb", {detail: reason}));
    help("");
    let port;
    try {
      port = await navigator.serial.requestPort();
      if (!port) return;
      await port.open({baudRate:115200, bufferSize:8192});
    } catch (e) {
      log("USB selection or open: " + e.name);
      help(e.name === "NotFoundError" ? "cancel" : e.name === "SecurityError" ? "blocked" : "busy");
      return;
    }
    const dialog = document.createElement("ewt-install-dialog");
    dialog.port = port;
    dialog.manifestPath = manifest;
    dialog.overrides = $("install").overrides;
    guideDialog(dialog, model, language(), log);
    dialog.addEventListener("closed", () => {
      // After an error the loader still owns reset and disconnect. Closing
      // here would race that cleanup when Return is pressed immediately.
      if (dialog._installState?.state === "error") return;
      if (port.readable && !port.readable.locked && !port.writable?.locked) {
        port.close().catch(e => log("USB close: " + e.name));
      }
    }, {once:true});
    document.body.appendChild(dialog);
  });
}
