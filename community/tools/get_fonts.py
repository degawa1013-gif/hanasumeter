#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Fetches the fonts of the web player once, so that visitors get them from the site itself and nobody else learns who is looking (public/fonts/, not in the repository).

    python3 tools/get_fonts.py            takes a few minutes, about a thousand small files; run it before the first release and when the font list changes

All of them are free fonts (SIL Open Font License or Apache License 2.0) from Google Fonts, as Google cuts them into pieces, and one that lies in src/fonts/ (M+ FONTS). The list of what is needed comes from the gadget's own fonts."""
import concurrent.futures, hashlib, json, pathlib, re, time, urllib.request
HERE = pathlib.Path(__file__).resolve().parent.parent
OUT = HERE / "public/fonts"; OUT.mkdir(parents=True, exist_ok=True)
UA = "Mozilla/5.0 (X11; Linux x86_64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0 Safari/537.36"
def get(url):
    for i in range(5):
        try: return urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": UA}), timeout=60).read()
        except Exception as e:
            if i == 4: raise SystemExit(f"{url}: {e}")
            time.sleep(1.5 * 2 ** i)
data = json.loads((HERE / "src/play/data.js").read_text(encoding="utf-8").split("const GADGET = ", 1)[1].rstrip().rstrip(";"))
OWN = {"PixelMplus12": HERE / "src/fonts/PixelMplus12-Regular.woff2"}
families = sorted({f for f in data["fonts"].values() if f not in data["embedded"] and f not in OWN} | {"Noto Sans JP"})
index, jobs = {}, {}
for f in families + ["Noto Emoji", "Material Icons"]:
    css = None
    for want in ([":wght@400;700", ""] if f != "Noto Emoji" else [":wght@500"]) if f != "Material Icons" else [""]:
        try: css = urllib.request.urlopen(urllib.request.Request("https://fonts.googleapis.com/css2?family=" + f.replace(" ", "+") + want + "&display=block", headers={"User-Agent": UA}), timeout=60).read().decode(); break
        except urllib.error.HTTPError: continue
        except OSError as e: raise SystemExit(f"fonts.googleapis.com につながりません。同じ行をもう一度打てば、続きから取ります。 / No way to fonts.googleapis.com ({e}). The same line once more goes on from there.")
    if not css: raise SystemExit("no such font: " + f)
    faces = []
    for block in re.findall(r"@font-face\s*{([^}]*)}", css):
        url = re.search(r"url\(([^)]+)\)", block)[1]; weight = re.search(r"font-weight:\s*(\d+)", block); rng = re.search(r"unicode-range:\s*([^;]+);", block)
        name = hashlib.sha256(url.encode()).hexdigest()[:16] + ".woff2"; jobs[name] = url; faces.append([int(weight[1]) if weight else 400, rng[1].strip().replace(" ", "") if rng else "", name])
    index[f] = faces
for f, src in OWN.items():
    b = src.read_bytes(); name = hashlib.sha256(b).hexdigest()[:16] + ".woff2"; (OUT / name).write_bytes(b); jobs[name] = None; index[f] = [[400, "", name]]
todo = [n for n in jobs if not (OUT / n).exists()]
def fetch(n):
    b = get(jobs[n]); assert b[:4] == b"wOF2", n; (OUT / (n + ".part")).write_bytes(b); (OUT / (n + ".part")).rename(OUT / n)
with concurrent.futures.ThreadPoolExecutor(8) as pool: list(pool.map(fetch, todo))
for old in OUT.glob("*.woff2"):
    if old.name not in jobs: old.unlink()
for f, faces in index.items(): (OUT / (f.lower().replace(" ", "-") + ".json")).write_text(json.dumps(faces, separators=(",", ":")), encoding="utf-8")
(OUT / "index.json").unlink(missing_ok=True)
(OUT / "README.txt").write_text("Fonts from Google Fonts, each under the SIL Open Font License 1.1 or the Apache License 2.0, as given at https://fonts.google.com/specimen/<name>:\n" + "\n".join(families + ["Noto Emoji", "Material Icons"]) + "\n\nPixelMplus12 (itouhiro/PixelMplus, after M+ BITMAP FONTS):\n" + (HERE / "src/fonts/PixelMplus12-LICENSE.txt").read_text(encoding="utf-8"), encoding="utf-8")
print(len(index), "families,", len(jobs), "files,", sum(p.stat().st_size for p in OUT.glob("*.woff2")) // 1024 // 1024, "MB,", len(todo), "new")
