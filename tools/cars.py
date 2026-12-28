#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The car files that come with the firmware (components/hana/cars/*.car.tsv; how they are written: docs/CARFILE.md) become C strings, and the table of who may be asked (who.tsv) a C table
and a part of hanadata.py. A Leaf name found out? Change cars/nissan-leaf-ze1.car.tsv and run this.
  python3 tools/cars.py          write them anew
  python3 tools/cars.py --check  only see whether they are fresh (the tests do)"""
import importlib.util, json, pathlib, re, sys

sys.dont_write_bytecode = True
ROOT = pathlib.Path(__file__).resolve().parent.parent
HANA = ROOT / "components" / "hana"
CARS = HANA / "cars"


def text(name): return (CARS / name).read_text(encoding="utf-8")


def wide(t):
    """the standard file for cars with 29-bit addresses (Honda): the same questions at another door"""
    t = t.replace("\t7E0\t", "\t18DA10F1\t").replace("\t7E8\t", "\t18DAF110\t").replace("\nbus\t11\t", "\nbus\t29\t").replace("\ncar\tstandard-obd\tAny car with standard OBD\t", "\ncar\tstandard-obd-29\tAny car with standard OBD and long addresses\t")
    if "7E0" in t or "7E8" in t or "standard-obd-29" not in t: raise SystemExit("standard-obd.car.tsv has changed: look at wide() in tools/cars.py")
    return t


def c_string(name, t):
    return f"static const char {name}[] =\n" + "\n".join("    " + json.dumps(l + "\n", ensure_ascii=False) for l in t.splitlines()) + ";\n"


def who():
    """[(makes, rule, addresses, words)], the lines of who.tsv, checked"""
    out, seen = [], set()
    for i, l in enumerate(text("who.tsv").splitlines(), 1):
        if not l.strip() or l.startswith("#"): continue
        f = l.split("\t")
        if len(f) != 4 or f[1] not in ("free", "parked", "never", "here"): raise SystemExit(f"who.tsv {i}: makes, rule, addresses, words")
        for m in f[0].split():
            for a in f[2].split():
                if not re.fullmatch(r"7[0-9A-F]{2}|18DA[0-9A-F]{2}F1", a) or not re.fullmatch(r"\*|[a-z]{2,11}", m): raise SystemExit(f"who.tsv {i}: {m} {a}")
                if (m, a) in seen: raise SystemExit(f"who.tsv {i}: twice: {m} {a}")
                seen.add((m, a))
        out.append(tuple(f))
    for m in {m for f in out for m in f[0].split()} - {"*"}:      # hana_raw.c, hanadata.py and carfile.js take makes that share a line for makes with the same rules
        if len({f[0] for f in out if m in f[0].split()}) > 1: raise SystemExit(f"who.tsv: {m} stands among different makes")
    return out


def between(t, a, b, new):
    i, j = t.index(a) + len(a), t.index(b)
    return t[:i] + "\n" + new + t[j:]


def wanted():
    standard = text("standard-obd.car.tsv")
    want = {HANA / "hana_cars.inc": "/* tools/cars.py makes this from cars/: don't change it here */\n" + c_string("CAR_LEAF", text("nissan-leaf-ze1.car.tsv")) + c_string("CAR_STANDARD", standard) + c_string("CAR_STANDARD_29", wide(standard)) + c_string("GADGET", text("gadget.tsv"))}
    rule = {"free": "HANA_ECU_FREE", "parked": "HANA_ECU_PARKED", "never": "HANA_ECU_NEVER", "here": "HANA_ECU_NEVER"}
    want[HANA / "hana_who.inc"] = "/* tools/cars.py makes this from cars/who.tsv: don't change it here */\n" + "".join(f'    {{"{m}", {rule[r]}, {str(r == "here").lower()}, "{a}", {json.dumps(w)}}},\n' for m, r, a, w in who())
    tool = HANA / "hanadata.py"
    if "# <who>" in tool.read_text(encoding="utf-8"):
        want[tool] = between(between(tool.read_text(encoding="utf-8"), "# <who>", "# </who>", "WHO = [\n" + "".join(f"    {json.dumps(chr(9).join(f))},\n" for f in who()) + "]\n"),
                             "# <gadget>", "# </gadget>", "GADGET = [\n" + "".join(f"    {json.dumps(l, ensure_ascii=False)},\n" for l in text("gadget.tsv").splitlines() if l.startswith("sig\t")) + "]\n")
    js = ROOT / "community" / "public" / "carfile.js"       # the gallery's reader, once it has these places
    if js.exists() and "// <who>" in js.read_text(encoding="utf-8"): want[js] = gallery(js.read_text(encoding="utf-8"))
    return want


def gallery(t):
    lines = ["\t".join(f) for f in who()]
    own = [l.split("\t")[1] for l in text("gadget.tsv").splitlines() if l.startswith("sig\t")]
    return between(between(t, "// <who>", "// </who>", "export const WHO = [\n" + "".join(f"  {json.dumps(l)},\n" for l in lines) + "];\n"), "// <own>", "// </own>", f"const OWN = new Set({json.dumps(own)});\n")


def checker():
    """hanadata.py as a module: it reads and checks car files, for Muse and for us"""
    s = importlib.util.spec_from_file_location("hanadata", HANA / "hanadata.py")
    m = importlib.util.module_from_spec(s)
    s.loader.exec_module(m)
    return m


def main():
    want = wanted()
    old = [f.name for f, t in want.items() if not f.exists() or f.read_text(encoding="utf-8") != t]
    if "--check" in sys.argv:
        if old: raise SystemExit(f"not fresh: {old}. Run python3 tools/cars.py")
    else:
        for f, t in want.items(): f.write_text(t, encoding="utf-8")
    m = checker()
    if hasattr(m, "read_car"):
        for f in sorted(CARS.glob("*.car.tsv")):
            c = m.read_car(f.read_bytes())
            if c.error: raise SystemExit(f"{f.name}: {c.error}")
            print(f"{f.name}: {len(c.sigs)} names, {len(c.nums)} numbers, {len(f.read_bytes())} bytes")
    if old and "--check" not in sys.argv: print("written:", ", ".join(old))


if __name__ == "__main__":
    main()
