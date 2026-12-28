#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""A stand-in for people without a gadget: it runs screens and programs with the same C code as the gadget (hanasim) and answers in the same form.

  gadget.py hana.screen '{"path": "workspace/hana-log/screens/main.js"}'
  gadget.py hana.screen '{"action": "look", "scene": "charging", "with": {"hour": 21}}'
  gadget.py hana.program '{"path": "workspace/hana-log/programs/watch.js", "name": "watch"}'
  gadget.py hana.data '{"set": {"weather": {"text": "晴れ", "temp": 8}}}'
  gadget.py hana.car '{"action": "load", "text": "standard"}'       from now on in a car with the official numbers alone; leaf (as at the beginning: the car with the most values), or the path of a car file

The folder workspace/ in the current folder stands for Muse's workspace. Versions and settings are kept in .gadget/.
Needs hanasim from components/canvas/sim/build.sh (HANASIM) and the font pack (HANASIM_FONTS)"""
import json, os, pathlib, re, shutil, subprocess, sys

HOME = pathlib.Path.home() / ".cache/hanasumeter"
SIM = os.environ.get("HANASIM", str(HOME / "sim/hanasim"))
FONTS = os.environ.get("HANASIM_FONTS", str(pathlib.Path(__file__).resolve().parents[1] / "components/canvas/fonts/fonts.bin"))
BASE, KEEP = pathlib.Path("workspace/hana-log"), pathlib.Path(".gadget")
CARS = pathlib.Path(__file__).resolve().parents[1] / "components/hana/cars"
SCENES = ("driving", "power", "regen", "light", "charging", "quick", "parked", "low", "cold", "off", "none", "night", "day")
LIMIT, VERSIONS = {False: 8, True: 4}, 12


class Bad(Exception):
    pass


def load():
    f = KEEP / "state.json"
    return json.loads(f.read_text()) if f.exists() else {"screens": [], "programs": [], "shown": None, "data": {}}


def save(s):
    KEEP.mkdir(exist_ok=True)
    (KEEP / "state.json").write_text(json.dumps(s, ensure_ascii=False, indent=1))
    (KEEP / "data.json").write_text(json.dumps(s["data"], ensure_ascii=False))


def folder(back):
    return BASE / ("programs" if back else "screens")


def kept(name, back, v):
    return KEEP / f"{'+' if back else ''}{name}@{v}.js"


def run(source, back, picture=None, sheet=None, **how):
    """runs it in hanasim. A program reads pictures and files beside itself, so it is copied to its place first"""
    here = folder(back)
    here.mkdir(parents=True, exist_ok=True)
    tmp = here / ".trial.js"
    shutil.copyfile(source, tmp)
    cmd = [SIM, "--fonts", FONTS]
    car = load().get("car")
    if car: cmd += ["--car", car]
    if (KEEP / "data.json").exists(): cmd += ["--data", str(KEEP / "data.json")]
    if back: cmd.append("--background")
    if picture: cmd += ["--picture", str(picture)]
    if sheet: cmd += ["--sheet", str(sheet)]
    for k, v in how.items():
        if v: cmd += [f"--{k}", v if isinstance(v, str) else json.dumps(v, ensure_ascii=False)]
    r = subprocess.run([*cmd, str(tmp)], capture_output=True, text=True, errors="replace", timeout=300)
    tmp.unlink()
    try: return json.loads(r.stdout, strict=False)
    except ValueError: raise Bad("the stand-in failed: " + (r.stderr or r.stdout)[-400:])


def explain(t):
    return t["error"] + (f" — line {t['line']}, column {t['column']}: {t['code']}" if t.get("line") else "")


def report(o, t):
    for mine, theirs in (("warnings", "notes"), ("console", "console"), ("text_sizes", "text_sizes"), ("actions_in_the_trial", "actions_in_the_trial"), ("shared_after_the_trial", "shared_after_the_trial")):
        if t.get(theirs): o[mine] = t[theirs]
    o["car_values_used"] = t.get("uses", [])


def listing(s):
    return {"screens": [c["name"] for c in s["screens"]], "programs": [c["name"] + (" (stopped)" if c.get("off") else "") for c in s["programs"]], "showing": s["shown"] or "standard",
            **({"starts_with": s["first"]} if s.get("first") else {}), "screen_sources": str(folder(False)), "program_sources": str(folder(True))}


def usable(name): return bool(re.fullmatch(r"[A-Za-z0-9_-]{1,16}", name)) and name != "standard"


def source(a):
    if a.get("path"):
        src = pathlib.Path(a["path"])
        if not src.is_file(): raise Bad(f"couldn't read {src}: no such file on the VM")
        code = src.read_bytes()
    else: code = a["code"].encode()
    if len(code) > 96 * 1024: raise Bad("the program is too long: 96 KB at most")
    return code


def look(s, a, c, name, back):
    given = a.get("path") or a.get("code")
    if a.get("scene") and a["scene"] not in SCENES: raise Bad("scene must be one of: " + ", ".join(SCENES))
    if given:
        KEEP.mkdir(exist_ok=True)
        src = KEEP / "try.js"
        src.write_bytes(source(a))
    elif not c and not back and not any(a.get(k) for k in ("scene", "with", "frames", "seconds")):
        return {"what": "the built-in screen is showing (the stand-in can't photograph it): its source is screens/standard.js"}
    else:
        if not c: raise Bad(f"there is no program called {name}")
        src = kept(name, back, c["version"])
    frames, real = int(float(a.get("frames") or 0)), not back and not given and not any(a.get(k) for k in ("scene", "with", "frames", "seconds"))
    png = folder(False) / ("now.png" if real else f"{(pathlib.Path(a['path']).stem if a.get('path') else 'try') if given else name}-{a.get('scene') or 'driving'}{'-frames' if frames > 1 else ''}.png")
    way = dict(scene=a.get("scene") or "driving", seconds=str(a.get("seconds") or ""), frames=str(frames or ""), every=str(int(float(a.get("every") or 0.1) * 1000)))
    w = a.get("with")
    way["with"] = w if isinstance(w, str) else json.dumps(w, ensure_ascii=False) if w else ""
    pic = {} if back else {"sheet": png} if frames > 1 else {"picture": png}
    t = run(src, back, **pic, **way)
    if not t["ok"]: raise Bad(explain(t))
    o = {} if back else {"picture": str(png)}
    if real: o["what"] = "the gadget's screen as it is right now"
    report(o, t)
    return o


def make(s, a, name, back):
    cards = s["programs" if back else "screens"]
    if len(cards) >= LIMIT[back] and not any(c["name"] == name for c in cards): raise Bad(f"there are already {LIMIT[back]}: remove one first (action remove), or replace one by giving its name")
    code = source(a)
    KEEP.mkdir(exist_ok=True)
    trial = KEEP / "trial.js"
    trial.write_bytes(code)
    folder(back).mkdir(parents=True, exist_ok=True)
    png, sheet = folder(False) / f"{name}.png", folder(False) / f"{name}-all.png"
    t = run(trial, back, *((None, None) if back else (png, sheet)))
    if not t["ok"]:
        more = "".join(f"\n{h}:\n" + "\n".join(t[k]) for h, k in (("Also noticed", "notes"), ("console", "console")) if t.get(k))
        raise Bad(f"{explain(t)}\nIt happened in the trial run, scene: {t['happened_while'] or 'starting'}. Nothing was changed: {'the previous version keeps running' if back else 'the previous screen is still showing'}.{more}")
    cards = s["programs" if back else "screens"]
    c = next((c for c in cards if c["name"] == name), None)
    if not c:
        c = {"name": name, "version": 0, "last": 0}
        cards.append(c)
    for v in range(c["version"] + 1, c["last"] + 1): kept(name, back, v).unlink(missing_ok=True)      # after an undo: the version that was refused goes
    c["version"] = c["last"] = v = c["last"] + 1
    c["off"] = False
    kept(name, back, v).write_bytes(code)
    if v > VERSIONS: kept(name, back, v - VERSIONS).unlink(missing_ok=True)
    if not back: s["shown"] = name
    own = folder(back) / f"{name}.js"
    own.write_bytes(code)
    o = {"program" if back else "screen": name, "version": v}
    if not back: o["picture"], o["all_situations"] = str(png), str(sheet)
    o["source"] = str(own)
    report(o, t)
    o["now"] = "running in the background. The car isn't connected, so it gets no values now (the sample values are for screens only): rehearse it with look" if back else "showing sample driving values for 90 seconds, because the car isn't connected (background programs don't get them)"
    if not back: o["next"] = "open both pictures and compare them with what the user asked for. If something isn't right, or a warning is true, fix the source and call hana.screen again before you answer"
    return o


def program(s, a, back):
    cards, act, name = s["programs" if back else "screens"], a.get("action"), a.get("name")
    if act == "try": act = "look"
    if act == "look" and (a.get("path") or a.get("code")): return look(s, a, None, "", back)
    if a.get("path") or a.get("code"):
        if not name:                    # that of the file. "main" only for code without a file: a long name must not replace the page called main
            name = pathlib.Path(a["path"]).name.split(".")[0] if a.get("path") else "main"
            if not usable(name): raise Bad("the name of this file can't be the name of a program: also give name, 1 to 16 letters, digits, - or _")
        if not usable(name): raise Bad("name must be 1 to 16 letters, digits, - or _")
        return make(s, a, name, back)
    act = act or ("show" if name else "list")
    if act == "list": return listing(s)
    if act == "first" and not back:     # leftmost, and shown at every start. "last shown" ends that
        name = name or s["shown"] or (cards[0]["name"] if cards else "main")
        last, c = name.startswith("last "), next((c for c in cards if c["name"] == name), None)
        if not c and not last and name != "standard": raise Bad(f"there is no screen called {name}")
        if c: cards.insert(0, cards.pop(cards.index(c)))
        s["first"] = "" if last else name
        if last: return listing(s)
        act = "standard" if name == "standard" else "show"
    if act == "standard" and not back:
        s["shown"] = None
        return listing(s)
    if back and not name and len(cards) != 1: raise Bad("which one? give name")
    name = name or (cards[0]["name"] if back else s["shown"] or (cards[0]["name"] if cards else "main"))
    c = next((c for c in cards if c["name"] == name), None)
    if act == "look": return look(s, a, c, name, back)
    if not c: raise Bad(f"there is no {'program' if back else 'screen'} called {name}")
    if act in ("undo", "redo"):
        step, v = -1 if act == "undo" else 1, c["version"]
        while 0 < v + step <= c["last"]:
            v += step
            if kept(name, back, v).exists():
                c["version"], own = v, folder(back) / f"{name}.js"
                shutil.copyfile(kept(name, back, v), own)
                o = {"program" if back else "screen": name, "version": v, "source": str(own)}
                if not back:
                    run(own, back, folder(False) / "now.png", scene="driving")
                    o["picture"] = str(folder(False) / "now.png")
                return o
        raise Bad(f"there is no {'earlier' if step < 0 else 'later'} version of {name}")
    if act == "remove":
        for v in range(1, c["last"] + 1): kept(name, back, v).unlink(missing_ok=True)
        cards.remove(c)
        if s["shown"] == name and not back: s["shown"] = cards[0]["name"] if cards else None
        if s.get("first") == name and not back: s["first"] = ""
        return listing(s)
    if act in ("show", "start"):
        c["off"] = False
        if not back: s["shown"] = name
        return listing(s)
    if act == "stop" and back:
        c["off"] = True
        return listing(s)
    raise Bad("action must be list, " + ("start, stop, undo, redo, look or remove" if back else "show, first, undo, redo, look, remove or standard"))


def main():
    if len(sys.argv) < 2: sys.exit(__doc__)
    cmd = sys.argv[1]
    s = load()
    try:
        a = json.loads(sys.argv[2]) if len(sys.argv) > 2 else {}
        if cmd in ("hana.screen", "hana.program"): p = program(s, a, cmd == "hana.program")
        elif cmd == "hana.data":
            if a.get("clear") in (True, "true"): s["data"] = {}
            elif a.get("set") is not None and not isinstance(a["set"], dict): raise Bad('set must be an object of values, e.g. {"weather":{"text":"晴れ","temp":8}}')
            for k, v in (a.get("set") or {}).items():
                if v is None: s["data"].pop(k, None)
                else: s["data"][k] = v
            p = {"data": s["data"]}
        elif cmd == "hana.hardware":
            if a.get("action") not in (None, "", "info", "test", "keep", "undo", "reset"): raise Bad("action must be test, keep, undo or reset; or give set; or nothing, to see what there is")
            p = {"board": "stand-in on a PC (it has no parts: pretend their answers with \"with\": {\"i2c\": ...})", "parts": {}, "plugged_into_port_A": [], "settings": a.get("set") or {}, "read_first": "workspace/hana-log/HARDWARE.md"}
        elif cmd == "hana.car":
            if a.get("action") not in (None, "", "load"): raise Bad("the stand-in only knows load: standard, leaf or the path of a car file")
            if a.get("action"):
                what = str(a.get("text") or "")
                f = {"leaf": None, "standard": CARS / "standard-obd.car.tsv"}.get(what, pathlib.Path(what))
                if f and not f.is_file(): raise Bad(f"there is no file {f}")
                s["car"] = str(f.resolve()) if f else None
            words = next(l for l in pathlib.Path(s.get("car") or CARS / "nissan-leaf-ze1.car.tsv").read_text(encoding="utf-8").splitlines() if l.startswith("car\t")).split("\t")
            p = {"car": {"id": words[1], "words": words[2], "kind": words[3]}, "note": "stand-in on a PC: a made-up car that answers everything its file names"}
        elif cmd == "hana.status": p = {"note": "stand-in on a PC: sample values", **listing(s)}
        elif cmd in ("hana.configure", "hana.record", "hana.mark", "hana.alert", "hana.sync"): p = {"accepted": a, "note": "stand-in on a PC: nothing was changed"}
        else: raise Bad(f"unknown command {cmd}")
        save(s)
        r = {"ok": True, "payload": p}
    except Bad as e: r = {"ok": False, "error": {"message": str(e)}}
    except ValueError as e: r = {"ok": False, "error": {"message": f"the parameters aren't JSON: {e}"}}
    print(json.dumps(r, ensure_ascii=False, indent=1))
    sys.exit(0 if r["ok"] else 1)


if __name__ == "__main__": main()
