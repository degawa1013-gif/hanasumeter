#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Puts together the web page that installs the firmware from Chrome or Edge: the SDK's own installer page (Apache-2.0, with a guided setup flow), with the two images of this project.

  PUBLIC=1 ./build.sh && PUBLIC=1 BOARD=cores3 ./build.sh       # images without a token
  python3 tools/site.py OUT [--name NAME] [--repo https://github.com/you/project]
  python3 -m http.server -d OUT                                                              # http://localhost:8000

It publishes nothing. The images hold no SDK token: the page asks everybody for their own and sends it over USB. It stops when an image has a token in it."""
import argparse, json, os, pathlib, re, shutil, subprocess, sys

ROOT = pathlib.Path(__file__).resolve().parent.parent
sys.path.insert(0, str(ROOT))
from installer.bridge import add_guide
SDK = pathlib.Path(os.environ.get("MUSE_SDK", pathlib.Path.home() / "dev/muse-gadget-sdk-hana")) / "web-flasher"
CACHE = pathlib.Path.home() / ".cache/hanasumeter"
BACK_EN = "{tried_en} It replaces what is on it now. To be able to go back, save that first. Linux, macOS: `python3 -m venv ~/esptool && ~/esptool/bin/pip install esptool`, then `~/esptool/bin/python -m esptool -p PORT read-flash 0 0x1000000 ~/factory.bin` (back again: `write-flash 0 ~/factory.bin`). Windows: `py -m pip install esptool`, then `py -m esptool -p PORT read-flash 0 0x1000000 factory.bin`. Installing takes about {min} minutes. An update keeps everything as long as \"Erase device\" stays empty. Before the gadget goes to somebody else, install once more, tick \"Erase device\" and enter no token: your token is on it."
BACK_JA = "{tried_ja}いま入っているものを上書きします。元に戻せるように、先に保存してください。Linux・macOS：`python3 -m venv ~/esptool && ~/esptool/bin/pip install esptool` のあと `~/esptool/bin/python -m esptool -p PORT read-flash 0 0x1000000 ~/factory.bin`（戻すときは `write-flash 0 ~/factory.bin`）。Windows：`py -m pip install esptool` のあと `py -m esptool -p PORT read-flash 0 0x1000000 factory.bin`。書き込みには約{min}分かかります。新しい版への入れ替えでは、「Erase device」（消去）にチェックを入れなければ、中身が残ります。人に渡す前には、もう一度書き込み、「Erase device」にチェックを入れて、トークンは入れないでください。本体にあなたのトークンが残っているためです。"
BOARDS = [
    dict(board="core2", name="M5Stack Core2 (v1.0, v1.1, v1.3, AWS) or Tough", usb=["10c4:ea60", "1a86:55d4"], build="ble-public", chip="esp32", min=8,
         tried_en="**We tested a development build on Core2 v1.1.** Core2 v1.0, v1.3, AWS and Tough were tested in an emulator only. The distributed firmware is untested on hardware.", tried_ja="**Core2 v1.1 の実機で確認したのは開発版です。** v1.0・v1.3・AWS・Tough はエミュレーターでのみ確認しています。配布ファイルは実機未確認です。 "),
    dict(board="cores3", name="M5Stack CoreS3, CoreS3 SE, CoreS3-Lite or StackChan", usb=["303a:1001"], build="cores3-ble-public", chip="esp32s3", min=2,
         tried_en="**We tested these models in an emulator only.**", tried_ja="**これらの機種はエミュレーターでのみ動作を確認しています。** "),
]


def change(text, old, new, where):
    if text.count(old) != 1: sys.exit(f"{where} has changed in the SDK ({text.count(old)} times): {old[:60]}")
    return text.replace(old, new)


def say(js, lang, key, new):
    """one text of the page: the first in i18n.js is English, the second Japanese"""
    found = list(re.finditer(rf'^    "{re.escape(key)}": "(?:[^"\\]|\\.)*",$', js, re.M))
    if len(found) != 2: sys.exit(f"i18n.js has changed in the SDK: {key}")
    m = found[lang]
    return js[:m.start()] + f"    {json.dumps(key)}: {json.dumps(new, ensure_ascii=False)}," + js[m.end():]


def add_play(out):
    """Publish only the static playground and the standalone simulator, with no gallery backend."""
    dst = out / "play"
    (dst / "engine").mkdir(parents=True, exist_ok=True)
    files = ("index.html", "style.css", "app.js", "data.js", "design.js", "dog.js", "face.js",
             "gif.js", "motor.js", "road.js", "studio.js", "bench.js", "trip.js", "muse.txt",
             "drives.json", "share.png")
    for name in files:
        shutil.copyfile(ROOT / "play" / name, dst / name)
    shutil.copyfile(ROOT / "community/public/play/index.html", dst / "engine/index.html")
    shutil.copyfile(ROOT / "LICENSE", dst / "LICENSE.txt")
    # Link previews need an absolute URL. Keep relative URLs for local builds.
    repo = os.environ.get("GITHUB_REPOSITORY", "")
    if re.fullmatch(r"[a-zA-Z0-9-]+/[a-zA-Z0-9._-]+", repo):
        owner, name = repo.split("/")
        f = dst / "index.html"
        base = f"https://{owner.lower()}.github.io/{name}/play/"
        html = change(f.read_text(), 'content="share.png"', f'content="{base}share.png"', "play/index.html")
        # A cached script from a previous release may expect a different DOM.
        sha = os.environ.get("GITHUB_SHA", "")
        if re.fullmatch(r"[0-9a-f]{40}", sha):
            html = re.sub(r'((?:src|href)="[a-z]+\.(?:js|css))"', rf'\1?v={sha}"', html)
        f.write_text(html)


def update_notes():
    """Apply the same board notes to the current release artifact. Keep build.json tied to its firmware."""
    out = pathlib.Path(os.environ["RUNNER_TEMP"]) / "site"
    if json.loads((out / "boards.json").read_text()) != [{k: b[k] for k in ("board", "name", "usb")} for b in BOARDS]:
        sys.exit("The published installer uses different boards")
    f = out / "i18n.js"
    text = f.read_text()
    for lang, template in enumerate((BACK_EN, BACK_JA)):
        for board in BOARDS:
            text = say(text, lang, "note." + board["board"], template.format(**board))
    f.write_text(text)
    # Keep all imports of a given module on the same URL, even with a cached installer.
    old = "?v=" + json.loads((out / "build.json").read_text())["commit"]
    for f in [out / "index.html", *out.glob("*.js")]:
        text = f.read_text()
        if old in text:
            f.write_text(text.replace(old, "?v=" + os.environ["GITHUB_SHA"]))

    add_guide(out, os.environ["GITHUB_SHA"], change, say)
    add_play(out)


def licences():
    """everything that goes out with the images, in one text: whoever hands out a program has to hand these out too"""
    idf = pathlib.Path(os.environ.get("IDF_PATH", pathlib.Path.home() / "esp/esp-idf-v6"))
    parts = [("This project", ROOT / "LICENSE"), ("What is in it and where it comes from", ROOT / "THIRD_PARTY.md"), ("Fonts and icons", ROOT / "components/canvas/fonts/NOTICE-fonts.txt"),
             ("QuickJS", ROOT / "components/canvas/third_party/quickjs/LICENSE"), ("Muse Gadget SDK", SDK.parent / "LICENSE"), ("ESP-IDF", idf / "LICENSE"), ("ESP-IDF: what is in it", idf / "docs/en/COPYRIGHT.rst")]
    c = idf / "components"
    parts += [("NimBLE (Bluetooth)", c / "bt/host/nimble/nimble/NOTICE"), ("lwIP (network)", c / "lwip/lwip/COPYING"), ("wpa_supplicant", c / "wpa_supplicant/COPYING"), ("newlib (C library)", c / "esp_libc/COPYING.NEWLIB"),
              ("picolibc (C library)", c / "esp_libc/COPYING.picolibc"), ("FreeRTOS", c / "freertos/FreeRTOS-Kernel/LICENSE.md"), ("SBC sound", SDK.parent / "xplat/libsbc/LICENSE")]
    parts += [(f.parent.name.replace("__", "/"), f) for f in sorted(ROOT.glob("managed_components/*/LICENSE*")) + sorted(p for p in (SDK.parent / "esp32").rglob("LICENSE*") if "build" not in p.parts and "managed_components" not in p.parts)]
    seen, out = {}, []
    for title, f in parts:
        if not f.exists(): sys.exit(f"no licence for {title}: {f}")
        t = f.read_text(errors="replace").strip()
        out.append(f"{'=' * 100}\n{title}\n{'=' * 100}\n\n" + (f"The same text as under {seen[t]}." if t in seen else t))
        seen.setdefault(t, title)
    head = (ROOT / "components/hana/bmi270_config.h").read_text()          # its licence stands at the head of the file
    out.append(f"{'=' * 100}\nBosch Sensortec BMI270 configuration\n{'=' * 100}\n\n" + head[:head.index("*/") + 2])
    return "\n\n\n".join(out) + "\n"


def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("out", type=pathlib.Path); p.add_argument("--name", default="Hanasumeter"); p.add_argument("--repo", default="")
    a = p.parse_args()
    if a.out.exists(): sys.exit(f"{a.out} exists already")
    for b in BOARDS:
        d = CACHE / b["build"]
        if not (d / "flasher_args.json").exists(): sys.exit(f"no build in {d}: PUBLIC=1 BOARD={b['board']} ./build.sh")
        for f in json.loads((d / "flasher_args.json").read_text())["flash_files"].values():
            if re.search(rb"mgst_[A-Za-z0-9_-]{43}", (d / f).read_bytes()): sys.exit(f"{d / f} has an SDK token in it. Build it with PUBLIC=1")
    a.out.mkdir(parents=True)
    for f in [SDK / "index.html", *SDK.glob("*.js")]: shutil.copy(f, a.out)
    shutil.copytree(SDK / "vendor/esp-web-tools", a.out / "vendor/esp-web-tools")
    (a.out / "LICENCES.txt").write_text(licences())
    for b in BOARDS: subprocess.run([sys.executable, SDK / "make_manifest.py", CACHE / b["build"], a.out / "firmware" / b["board"], a.name], check=True)
    (a.out / "boards.json").write_text(json.dumps([{k: b[k] for k in ("board", "name", "usb")} for b in BOARDS], indent=2) + "\n")

    en = f"{a.name}: installer"
    lede = ("Install the 0.6.0 preview on an M5Stack with Chrome or Edge on a computer. This version has not been road-tested. The 553 km Nissan Leaf ZE1 drive used 0.5.0. No other car has been tested on the road. Independent project, unaffiliated with Meta, M5Stack or any car maker.",
            "PC の Chrome または Edge から M5Stack に 0.6.0 試用版を書き込みます。この版は実車未走行です。日産リーフ ZE1 で 553 km 走行したのは 0.5.0 です。ほかの車種は実車未確認です。Meta、M5Stack、自動車メーカーとは関係のない個人の作品です。")
    changed = f"Changed for {a.name}: names, texts and the list of boards"
    f = a.out / "index.html"
    t = f.read_text()
    t = change(t, "<!DOCTYPE html>\n", f"<!DOCTYPE html>\n<!-- {changed} -->\n", "index.html")
    t = change(t, "<title>Muse Gadget Web Flasher</title>", f"<title>{en}</title>", "index.html")
    t = change(t, '<h1 data-i18n="page.title">Muse Gadget Web Flasher</h1>', f'<h1 data-i18n="page.title">{en}</h1>', "index.html")
    t = re.sub(r'(<p class="lede" data-i18n="page.lede">)[^<]*', lambda m: m[1] + lede[0], t, count=1)
    t = change(t, '<details class="card" id="settings">', '<details class="card" id="settings" hidden>', "index.html")      # made for the SDK's own screens
    t = change(t, 'href="https://github.com/meta/muse-gadget-sdk"', f'href="{a.repo or "https://github.com/meta/muse-gadget-sdk"}"', "index.html")
    t = change(t, "    </footer>", '      <a href="LICENCES.txt">Licences</a>\n    </footer>', "index.html")
    f.write_text(t)
    f = a.out / "i18n.js"
    t = f"// {changed}\n" + f.read_text()
    for lang, title, words, back in ((0, en, lede[0], BACK_EN), (1, f"{a.name} の書き込み", lede[1], BACK_JA)):
        t = say(t, lang, "page.title", title)
        t = say(t, lang, "page.lede", words)
        spot = list(re.finditer(r'^    "page\.title": ', t, re.M))[lang].start()
        t = t[:spot] + "".join(f'    "note.{b["board"]}": {json.dumps(back.format(**b), ensure_ascii=False)},\n' for b in BOARDS) + t[spot:]
    f.write_text(t)
    commit = subprocess.run(["git", "-C", ROOT, "rev-parse", "HEAD"], capture_output=True, text=True).stdout.strip()
    subprocess.run([sys.executable, SDK / "stamp_modules.py", a.out, commit or "local"], check=True)
    (a.out / "build.json").write_text(json.dumps({"commit": commit}) + "\n")
    add_guide(a.out, commit or "local", change, say)
    add_play(a.out)
    for x in (a.out, *a.out.rglob("*")): x.chmod(0o755 if x.is_dir() else 0o644)      # copies from a folder only its owner may read: GitHub Pages refuses those
    size = sum(x.stat().st_size for x in a.out.rglob("*") if x.is_file())
    print(f"{a.out}: {size / 1e6:.1f} MB. " + ", ".join(f"{b['board']} {json.loads((a.out / 'firmware' / b['board'] / 'manifest.json').read_text())['version']}" for b in BOARDS))


if __name__ == "__main__": main()
