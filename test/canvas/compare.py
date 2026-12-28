#!/usr/bin/env python3
"""Draws cases.js with Chrome and with this engine and compares the pictures. Usage: compare.py FOLDER [name ...]. Needs google-chrome, hanasim (HANASIM, or components/canvas/sim/build.sh), Pillow and numpy.
Text is compared only with TEST_FONT, the same letters as a TTF (components/canvas/fonts/build_fonts.py makes ttf/jp-gothic.ttf; needs fontTools). textBaseline middle and bold differ from the browser on purpose (canvas_font.c)."""
import concurrent.futures as cf, json, os, pathlib, re, subprocess, sys
import numpy as np
from PIL import Image
HERE = pathlib.Path(__file__).resolve().parent
OUT = pathlib.Path(sys.argv[1]).resolve(); OUT.mkdir(parents=True, exist_ok=True)
SRC = (HERE / "cases.js").read_text()
SIM = os.environ.get("HANASIM", str(pathlib.Path.home() / ".cache/hanasumeter/sim/hanasim"))
os.environ["HANASIM_FONTS"] = os.environ.get("HANASIM_FONTS") or str(HERE.parents[1] / "components/canvas/fonts/fonts.bin")
names = sys.argv[2:] or [n for n in re.findall(r"^  (\w+)\(ctx\)", SRC, re.M) if n != "text" or os.environ.get("TEST_FONT")]
font = ""
if os.environ.get("TEST_FONT"):   # this material lacks the tables a browser wants (OS/2, post, name)
    from fontTools.fontBuilder import FontBuilder
    from fontTools.ttLib import TTFont
    f = TTFont(os.environ["TEST_FONT"]); u = f["head"].unitsPerEm; f.setGlyphOrder([f"g{i}" for i in range(f["maxp"].numGlyphs)]); f["glyf"]; b = FontBuilder(font=f)
    b.setupNameTable({"familyName": "jp-gothic", "styleName": "Regular"}); b.setupPost(keepGlyphNames=False)
    b.setupOS2(sTypoAscender=round(.88 * u), sTypoDescender=-round(.12 * u), usWinAscent=f["hhea"].ascent, usWinDescent=-f["hhea"].descent)
    f.save(OUT / "font.ttf")
    font = f"@font-face{{font-family:jp-gothic;src:url('file://{OUT}/font.ttf')}}"
def one(n):
    (OUT / f"{n}.html").write_text(f"<style>{font}body{{margin:0;background:#000}}canvas{{display:block}}</style><canvas id=c width=320 height=240></canvas><script>{SRC}\n"
        f"document.fonts.load('20px jp-gothic','あA').then(()=>CASES.{n}(document.getElementById('c').getContext('2d')))</script>")
    (OUT / f"{n}.js").write_text(f"{SRC}\nCASES.{n}(ctx);")
    subprocess.run(["google-chrome", "--headless=new", "--disable-gpu", "--hide-scrollbars", "--force-device-scale-factor=1", "--allow-file-access-from-files", f"--user-data-dir={OUT}/chrome-{n}", "--window-size=320,240",
                    "--virtual-time-budget=2000", f"--screenshot={OUT}/{n}.chrome.png", f"file://{OUT}/{n}.html"], check=True, capture_output=True)
    r = subprocess.run([SIM, "--picture", f"{OUT}/{n}.ours.png", f"{OUT}/{n}.js"], capture_output=True, text=True)
    if r.returncode: return n, None, r.stdout[:600] + r.stderr[:300]
    a, b = (np.asarray(Image.open(OUT / f"{n}.{k}.png").convert("RGB")).astype(int)[:240, :320] for k in ("chrome", "ours"))
    d = np.abs(a - b).max(axis=2)
    Image.fromarray(np.concatenate([a, b, np.repeat(np.minimum(d * 3, 255)[:, :, None], 3, 2)], 1).astype("uint8")).resize((1920, 480), Image.NEAREST).save(OUT / f"{n}.side.png")
    return n, (d.mean(), (d > 24).mean() * 100, (d > 80).mean() * 100), ""
with cf.ThreadPoolExecutor(6) as ex:
    bad = 0
    for n, m, e in ex.map(one, names):
        if m is None: print(f"{n:11} doesn't run: {e}"); bad += 1; continue
        flag = "NG" if m[2] > (1 if n == "text" else 0.35) or m[1] > (5 if n == "text" else 2.5) else "ok"; bad += flag == "NG"
        print(f"{n:11} differs by {m[0]:5.2f} on average, by over 24 in {m[1]:5.2f}%, by over 80 in {m[2]:5.2f}%  {flag}")
sys.exit(bool(bad))
