# SPDX-License-Identifier: MIT
"""Wrap the pinned Muse SDK installer. Refuse SDK changes at each integration point.
The SDK still owns the board manifest, real USB actions, read-back and token delivery.
"""
import json
import pathlib
import re

HERE = pathlib.Path(__file__).resolve().parent


def check_builds(out):
    """Catch stale local builds and reversed board families before publishing."""
    guide = (HERE / "guide.html").read_text()
    expected = re.search(r'data-en="([0-9.]+) preview"', guide)[1]
    for family, chip in (("core2", "ESP32"), ("cores3", "ESP32-S3")):
        manifest = json.loads((out / "firmware" / family / "manifest.json").read_text())
        builds = manifest["builds"]
        if manifest["version"] != expected or [b["chipFamily"] for b in builds] != [chip]:
            raise ValueError(f"{family}: expected {chip} {expected}, got {manifest['version']} for {[b['chipFamily'] for b in builds]}")


def add_guide(out, stamp, change, say):
    check_builds(out)
    if not re.fullmatch(r"[a-fA-F0-9]{7,40}|local", stamp):
        raise ValueError("Invalid installer asset version")
    for name in ("start.js", "start.css", "shelf.css", "shelf.js", "shelf.webp", "pair.png", "core2-usb.js", "usb-guide.js", "approve.png"):
        (out / name).write_bytes((HERE / name).read_bytes())
    for language in ("ja", "en"):
        for ext in ("jpg", "mp4", "vtt"):
            name = f"setup.{language}.{ext}"
            (out / name).write_bytes((HERE / name).read_bytes())
        for screen in ("lab", "dial", "dusk"):
            name = f"pair-{screen}.{language}.png"
            (out / name).write_bytes((HERE / name).read_bytes())
        for state in ("search", "connect", "check", "ready"):
            name = f"{state}.{language}.png"
            (out / name).write_bytes((HERE / name).read_bytes())
        for suffix in ("gif", "png"):
            example = HERE.parent / "docs" / f"demo.{language}.{suffix}"
            (out / example.name).write_bytes(example.read_bytes())
    index, sdk, words = (out / name for name in ("index.html", "page.js", "i18n.js"))
    html = index.read_text()
    if 'id="choose"' in html:  # A later release artifact already has a guide.
        # Rebuild from the embedded SDK template, never wrap a guide twice.
        html = (out / 'sdk-template.txt').read_text()
    (out / 'sdk-template.txt').write_text(html)
    script = sdk.read_text()
    if script.startswith('// Hanasumeter setup:'):
        script = (out / 'sdk-source.txt').read_text()
    (out / 'sdk-source.txt').write_text(script)
    # When refreshing a tagged release the original template still refers to its tag.
    def version(text):
        return re.sub(r'\?v=[0-9a-f]{7,40}\b', '?v=' + stamp, text)
    html, script = version(html), version(script)
    def patch(old, new):
        nonlocal script
        script = change(script, old, new, 'page.js')
    patch('"SerialPort" in window ? installPacedSerial', '"SerialPort" in window && navigator.serial?.requestPort ? installPacedSerial')
    patch('const log = createSessionLog();', f'''import {{ installState, skipErrorReopen }} from "./core2-usb.js?v={stamp}";
import {{ installUsbGuide, maintenance }} from "./usb-guide.js?v={stamp}";
const log = createSessionLog();''')
    patch('erase: board?.erase ?? true', 'erase: maintenance() && !token() && board?.erase !== false')
    patch('      onState: (state) => {', '''      onState: (state) => {
        if (installRun) installState(installRun, state, window.esploader, language(), text => log.add("install", text));''')
    patch('        if (!s) return !closingDialogs.has(dialog);', '''        if (!s || !$("consent").checked || s.board !== board || s.port !== dialog.port) return false;''')
    patch('        const hold = awaitingOpen.get(port);', '''        const hold = awaitingOpen.get(port);
        if (skipErrorReopen(port, hold)) return;''')
    patch('        const pending = lastClose.get(port)?.pending;', '''        const pending = lastClose.get(port)?.pending;
        // Both the loader and the closed dialog call close(). Leave the first
        // close to the loader while it holds the reader, and do not close twice.
        if (installRun?.failed && installRun.port === port &&
            (pending || (!port.readable && !port.writable) || port.readable?.locked || port.writable?.locked)) {
          return Promise.resolve();
        }''')
    patch('const redraw = () => {', '''const requested = new URLSearchParams(location.search).get("lang");
if (requested === "ja" || requested === "en") setLanguage(requested);
const redraw = () => {''')
    patch('    redraw();', '''    redraw();
    document.dispatchEvent(new Event("hana-language"));''')
    patch('  $("token-warning").hidden = Boolean(saved);', '''  $("token-warning").hidden = Boolean(saved);
  $("consent").checked = false;
  $("maintenance").checked = false;
  $("skip-token").closest("label").hidden = Boolean(saved);
  if (saved) $("skip-token").checked = false;
  renderControls();''')
    patch('    select.focus();', '    $("consent").focus(); $("consent").scrollIntoView({block: "center"});')
    patch('  if (versionReading) $("install-activate").disabled = $("send-token").disabled = true;', '''  if (versionReading) $("install-activate").disabled = $("send-token").disabled = true;
  const noToken = $("token-saved").hidden && (!$("skip-token").checked || tokenInput.value.trim() || token());
  const selected = $("board").value;
  const validBoard = ["core2", "cores3"].includes(selected) && $("write").dataset.selected === selected;
  if (!validBoard) $("install-activate").disabled = $("send-token").disabled = $("check-version").disabled = true;
  if (!$("consent").checked || noToken) $("install-activate").disabled = true;
  if ($("token-saved").hidden) $("send-token").disabled = true;
  tokenInput.disabled = $("change-token").hidden = $("clear-token").hidden = select.disabled;
  for (const id of ["consent","skip-token","maintenance","pasteToken","all-ports"]) $(id).disabled = select.disabled;
  $("maintenanceRow").hidden = !$("skip-token").checked || Boolean(token());''')
    patch('    storedIt();\n  } catch (e) {', '''    storedIt();
    document.dispatchEvent(new Event("hana-delivered"));
  } catch (e) {''')
    script += '''
$("consent").checked = $("skip-token").checked = $("maintenance").checked = false;
if (pacing) installUsbGuide(language, text => log.add("install", text));
$("pasteToken").addEventListener("click", async () => {
  const current = tokenInput.value;
  let value;
  try { value = (await navigator.clipboard.readText()).trim(); } catch {}
  if (tokenInput.disabled || $("token-entry").hidden || $("write").hidden || current !== tokenInput.value) return;
  if (value && isSdkToken(value)) {
    tokenInput.value = value;
    tokenInput.dispatchEvent(new Event("input", {bubbles:true}));
    return;
  }
  tokenInput.focus();
  $("pasteHelp").hidden = false;
});
tokenInput.addEventListener("input", () => $("pasteHelp").hidden = true);
$("consent").addEventListener("change", renderSettings);
$("maintenance").addEventListener("change", () => {
  $("consent").checked = false;
  renderSettings();
});
$("skip-token").addEventListener("change", () => {
  $("maintenance").checked = false;
  $("consent").checked = false;
  renderSettings();
});
tokenInput.addEventListener("input", renderSettings);
renderSettings();
document.documentElement.dataset.sdkReady = "yes";
document.dispatchEvent(new Event("hana-ready"));
'''
    sdk.write_text('// Hanasumeter setup: explicit overwrite approval and guide events added.\n' + script)
    translations = {
        'page.title': ('Hanasumeter · M5Stack setup', 'ハナスメーター｜M5Stackに入れる'),
        'token.heading': ('Get a Muse SDK token', 'MuseのSDKトークンを用意'),
        'token.intro.before': ('', ''),
        'token.intro.after': (' opens in a new tab. Paste your own token here. It goes to the device over USB. Keep it out of chat.', ' で作成し、下に貼り付けます。USB経由で本体に渡します。会話には貼らないでください。'),
        'install.heading': ('Write to the M5Stack', '本体に書き込む'),
        'install.note': ('Keep the tab in front and the cable connected. After a verified installation and token delivery, the pairing guide opens.', '確認が終わるまでこのタブを手前に置き、ケーブルを抜かないでください。書き込みの確認とトークン送信が終わると登録手順が開きます。'),
        'log.note': ('Check the contents before sharing logs.', 'ログを共有する前に内容を確認してください。'),
        'install.needToken': ('Installed and checked ({version}). To pair a new device, enter your token and send it under “Already installed?”.', '書き込みと確認が完了しました（{version}）。新規登録には上でトークンを入力し、「インストール済みの場合」から送信してください。'),
        'already.needToken': ('Enter your token above first.', '先に上の欄にトークンを入力してください。'),
    }
    i18n = words.read_text()
    for k, texts in translations.items():
        for lang, text in enumerate(texts):
            i18n = say(i18n, lang, k, text)
    words.write_text(i18n)
    header, body = html.split('  <main>\n')
    _, tail = body.split('    <footer class="note">')
    language = body[body.index('<div class="lang"'):body.index('    </header>')]
    native = body[body.index('<section class="card step"'):body.index('    <footer class="note">')]
    marker = '<p id="board-note" class="warning"></p>'
    native = change(native, marker, '', 'SDK board note')
    native = change(native, '<label class="field" for="board"', '<label hidden class="field" for="board"', 'board label')
    native = change(native, '<select id="board">', '<select hidden id="board" autocomplete="off">', 'board choice')
    # Move the all-ports override into troubleshooting, away from the normal path.
    ports = native[native.index('<label class="checkbox" id="all-ports-row">'):native.index('<p id="token-warning"')]
    native = change(native, ports, '', 'port filter')
    help_html = (HERE / 'usb-help.html').read_text() + ports + '</details></details>'
    native = change(native, '<div class="log-row">', help_html + '<div class="log-row">', 'port help')
    native = change(native, 'data-i18n="install.button" disabled>Connect &amp; install', 'data-en="Choose USB port" disabled>USBポートを選ぶ', 'connect')
    token_intro = native[native.index('<p><span data-i18n="token.intro.before">'):native.index('<label class="field" for="token"')]
    native = change(native, token_intro, (HERE / 'token.html').read_text(), 'token intro')
    native = change(native, '<input id="token"', '<div class="pasteRow"><input id="token"', 'token field')
    native = change(native, '<p id="token-check"', '''<button type="button" id="pasteToken" data-en="Paste">貼り付け</button></div>
        <p id="pasteHelp" class="note" role="status" hidden data-en="Copy the whole SDK token starting with mgst_ and paste it into the field with Ctrl+V (⌘V on Mac).">mgst_ で始まるSDKトークンをすべてコピーし、入力欄で Ctrl+V（Macは⌘V）を押してください。</p>
        <p id="token-check"''', 'paste token')
    native = change(native, '<div class="log-row">', '<details class="logs"><summary data-en="Troubleshooting log">エラー時のログを保存</summary><div class="log-row">', 'log')
    end_log = '      </div>\n    </section>\n\n    <details class="card" id="already">'
    native = change(native, end_log, '      </details>\n' + end_log, 'log layout')
    native = change(native, '<div class="install-row">', (HERE / 'write.html').read_text() + '<div class="install-row">', 'SDK install')
    native = change(native, '<div class="remember">', '''<details class="options"><summary data-en="Token options and updates">保存設定・更新時のオプション</summary>
        <div class="remember">''', 'SDK options')
    native = change(native, '    </section>\n\n    <section class="card step" id="step-install">', '''      <label class="checkbox"><input type="checkbox" id="skip-token" autocomplete="off">
          <span data-en="Update or maintenance only · Install without entering a new token. A token is required for pairing.">更新・保守用にトークンを送らずに書き込む（新規登録にはトークンが必要）</span>
        </label>
        <label id="maintenanceRow" hidden class="checkbox"><input type="checkbox" id="maintenance" autocomplete="off">
          <span data-en="Maintenance only · Open the original English menu for full erase or serial logs.">保守用に全消去・シリアルログのメニューを開く（英語）</span>
        </label></details>
    </section>

    <section class="card step" id="step-install">''', 'SDK token options')
    guide = (HERE / 'guide.html').read_text()
    for token, content in [('LANG', language), ('SDK', native), ('BACKUP', marker), ('HARDWARE', (HERE / 'hardware.html').read_text())]:
        guide = change(guide, f'<!--{token}-->', content, 'guide.html')
    # This image contains only the public URL. Never direct users of a fork to the original.
    guide = change(guide, 'id="scan"', 'id="scan" data-base="https://degawa1013-gif.github.io/hanasumeter/"', 'guide.html')
    guide = change(guide, 'src="pair.png"', f'src="pair.png?v={stamp}"', 'guide.html')
    guide = change(guide, 'src="shelf.webp"', f'src="shelf.webp?v={stamp}"', 'guide.html')
    header = re.sub(r'<title>[^<]*</title>', '<title>ハナスメーター｜リーフに取り付ける · M5Stack setup</title>', header)
    header = change(header, '<!-- Changed for ', '<!-- Guided setup added. Changed for ', 'SDK attribution')
    header = change(header, '</head>', f'''  <meta name="referrer" content="no-referrer">
  <meta name="description" content="Museに話しかけて、リーフ ZE1の追加メーターを自分好みに。M5Stackに表示する項目や配置、色をコードを書かずに変えられます。">
  <link rel="stylesheet" href="start.css?v={stamp}">
  <link rel="stylesheet" href="shelf.css?v={stamp}">
  <script type="module" src="start.js?v={stamp}"></script>
  <script type="module" src="shelf.js?v={stamp}"></script>
</head>''', 'guide head')
    index.write_text(header + '  <main>\n' + guide + '\n    <footer class="note">' + tail)
