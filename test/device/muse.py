#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""PC を iPhone と Muse の代わりにして、Muse の命令を本物の Bluetooth の道で送る。iPhone も Muse も要らない。
先に talk.py の backup と pair（登録が PC のものに入れ替わる。終わったら restore）。

  muse.py call 命令 [JSON]       1 つ送って、答えを出す:  muse.py call hana.screen '{"path": "workspace/hana-log/screens/my.js"}'
  muse.py serve                 つないだまま、標準入力の「命令 JSON」を 1 行ずつ送る。人や AI が Muse の役をするとき。
                                命令の説明（本物の Muse が読むもの）は commands.json に書き出す
  muse.py check                 命令・ファイル・絵・同時の頼み・切れる道を、ひと通り確かめる

--root のフォルダが、Muse の作業場所（workspace/）の親になる。本体が送ってきた説明書・記録・絵も、ここに入る"""
import argparse, asyncio, io, json, pathlib, sys
from phone import Phone, R, Usb, Vm

HOME = "workspace/hana-log/"
bad = 0


def ok(name, fine, more=""):
    global bad
    bad += not fine
    print("ok " if fine else "NG ", name, "" if fine else str(more)[:500], flush=True)


def page(word, colour="#203040"):
    return f"function draw() {{ ctx.fillStyle = '{colour}'; ctx.fillRect(0, 0, 320, 240); ctx.fillStyle = '#fff'; ctx.font = 'bold 60px sans-serif'; ctx.textAlign = 'center'; ctx.fillText(car.dash.toFixed(0) + '%', 160, 140); ctx.fillText('{word}', 160, 205); }}"


async def check(vm):
    from PIL import Image

    def put(path, data):
        f = vm.root / HOME / path
        f.parent.mkdir(parents=True, exist_ok=True)
        f.write_bytes(data if isinstance(data, bytes) else data.encode())
        return HOME + path

    def size(path):
        try:
            with Image.open(vm.root / path) as im: im.load(); return im.size
        except Exception as e: return repr(e)

    async def screen(**a): r = await vm.invoke("hana.screen", a); return r, r.get("payload") or {}, json.dumps(r, ensure_ascii=False)
    r, o, _ = await screen()
    free = 8 - len(o.get("screens", []))
    if free < 3 or len(o.get("programs", [])) > 3: raise SystemExit("画面を 5 枚まで、裏のプログラムを 3 つまでにしてから")
    p = put("screens/zz1.js", page("one"))
    r, o, t = await screen(path=p)
    ok(f"ファイルから画面を作る（{r['sec']} 秒）", r["ok"] and o.get("screen") == "zz1" and o.get("version") == 1, t)
    ok("絵が 2 枚届く", size(o.get("picture", "")) == (320, 240) and size(o.get("all_situations", "")) == (660, 417), vm.uploads[-3:])
    put("screens/zz1.js", "function draw() {\n  nothing.here(); }")
    r, o, t = await screen(path=p)
    ok("間違いは、行つきで断る", not r["ok"] and "line 2" in t, t)
    put("screens/zz1.js", page("two", "#402030"))
    r, o, t = await screen(path=p)
    ok("直すと 2 版になる", r["ok"] and o.get("version") == 2, t)
    r, o, t = await screen(action="undo")
    ok("戻すと、元のファイルも戻る", r["ok"] and "one" in (vm.root / p).read_text(), t)
    r, o, t = await screen(action="look")
    ok("いまの画面の絵", r["ok"] and size(o.get("picture", "")) == (320, 240), t)
    r, o, t = await screen(action="look", path=p, scene="charging", frames=4, every=0.2, **{"with": {"hour": 21.5, "dash": 42}})
    ok("試しの絵を並べる", r["ok"] and size(o.get("picture", ""))[0] == 660, t)
    b = io.BytesIO()
    Image.effect_noise((200, 150), 90).convert("RGB").save(b, "PNG")
    put("screens/zz.png", b.getvalue()); put("screens/zz.json", '{"a": [1, 2, 3]}')
    q = put("screens/zz2.js", "const im = new Image(); im.src = 'zz.png'; const t = await (await fetch('zz.json')).json(); console.log('got ' + t.a.length); function draw() { ctx.fillStyle = '#000'; ctx.fillRect(0, 0, 320, 240); if (im.complete && im.width) ctx.drawImage(im, 0, 0, 320, 240); }")
    r, o, t = await screen(path=q)
    ok("絵と文書を取り寄せる", r["ok"] and "got 3" in t and len(set(Image.open(vm.root / o["picture"]).convert("L").getdata())) > 40, t)
    r, o, t = await screen(path=put("screens/zz3.js", page("long") + "\n// " + "あ" * 28000))
    ok(f"84 KB のプログラム（{r['sec']} 秒）", r["ok"], t)
    for path in ("screens/none.js", "screens/zzbig.js"):
        if "big" in path: put(path, "//" + "x" * 99000)
        r, o, t = await screen(path=HOME + path)
        ok(f"断る: {path}", not r["ok"] and "返事が来ない" not in t, t)
    r = await vm.invoke("hana.program", {"path": put("programs/zz.js", "function update() { shared.zz = (shared.zz ?? 0) + 1; }")})
    ok("裏のプログラム", r["ok"], r)
    r = await vm.invoke("hana.data", {"set": {"zz": {"text": "晴れ"}}})
    ok("hana.data", r["ok"] and r["payload"]["data"]["zz"]["text"] == "晴れ", r)
    all_ = await asyncio.gather(vm.invoke("hana.status"), vm.invoke("hana.screen", {"path": p}), vm.invoke("hana.data", {"set": {"zz": None}}), vm.invoke("hana.program"))
    ok("4 つ同時に頼む", all(x["ok"] for x in all_), all_)
    ok("知らない命令は断る", not (await vm.invoke("hana.nothing"))["ok"])
    for when in (0.3, 2.5, 6.5):
        t = asyncio.create_task(vm.invoke("hana.screen", {"path": p}, 12))
        await asyncio.sleep(when)
        await vm.close(R.NO_NETWORK); await asyncio.sleep(1.5); await vm.reopen(); await t
        ok(f"頼んで {when} 秒で道が閉じても、開き直せば動く", (await vm.invoke("hana.status"))["ok"])
    vm.refuse = 2
    r, o, t = await screen(path=p)
    ok("絵の置き場に断られたら、そう伝える", r["ok"] and "picture_error" in t, t)
    vm.refuse, vm.slow = 0, 1.5
    r, o, t = await screen(path=p)
    ok(f"遅いサーバでも作れる（{r['sec']} 秒）", r["ok"], t)
    vm.slow = 0
    for n in ("zz1", "zz2", "zz3"): await screen(name=n, action="remove")
    await vm.invoke("hana.program", {"name": "zz", "action": "remove"})


async def serve(vm):
    (vm.root / "commands.json").write_text(json.dumps(vm.register["commands_v2"], ensure_ascii=False, indent=1))
    print("つながった。命令と JSON を 1 行で（空行で終わり）。作業場所:", vm.root, "Muse が読む命令の説明: commands.json", flush=True)
    while line := (await asyncio.to_thread(sys.stdin.readline)).strip():
        command, _, params = line.partition(" ")
        try: r = await vm.invoke(command, json.loads(params or "{}"))
        except ValueError as e: r = {"ok": False, "error": f"JSON ではない: {e}"}
        print(json.dumps(r, ensure_ascii=False), flush=True)


async def main():
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("what", choices=("call", "serve", "check"))
    p.add_argument("command", nargs="?", default="hana.status")
    p.add_argument("params", nargs="?", default="{}")
    p.add_argument("--root", default="muse-vm")
    p.add_argument("--port", default="/dev/ttyACM0")
    p.add_argument("--log", help="本体の USB に出た行を、時刻つきで残すファイル")
    a = p.parse_args()
    async with Phone(Usb(a.port, a.log)) as phone:
        await phone.ready()
        vm = Vm(phone, a.root)
        await vm.open()
        if a.what == "call": print(json.dumps(await vm.invoke(a.command, json.loads(a.params)), ensure_ascii=False, indent=1))
        else: await {"serve": serve, "check": check}[a.what](vm)
        await vm.close()
    sys.exit(bool(bad))


if __name__ == "__main__": asyncio.run(main())
