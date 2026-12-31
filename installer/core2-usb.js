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

export function core2State(run, state, loader, lang, log) {
  if (state.state === "initializing" && state.details?.done === false) {
    prepare(run.port, loader, log);
    return;
  }
  if (state.state !== "error" || state.details?.error !== "failed_initialize") return;
  const {dialog, port} = run;
  if (!dialog._renderInstall || !dialog._closeDialog) return;
  run.initFailed = true;
  skipReopen.add(port);
  const ja = lang === "ja";
  const title = ja ? "Core2と通信できませんでした" : "Could not connect to Core2";
  const content = document.createElement("div");
  content.slot = "content";
  content.textContent = ja
    ? "「設定に戻る」を選び、Core2底面のリセットボタン（RST）を一度押してください。もう一度「接続してインストール」を選び、Erase device はオフのまま進めます。"
    : "Return to setup, press the reset button (RST) on the bottom of the Core2 once, then choose Connect & install again. Leave Erase device unchecked.";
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
