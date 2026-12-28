#!/usr/bin/env python3
"""Builds the font pack: download (pinned, sha256-checked) -> static instance -> subset -> overlaps removed -> outlines
re-fitted with fewer points -> minimal TrueType files -> one packed binary with a directory and CSS aliases.

  uv venv --python 3.12 venv && uv pip install --python venv/bin/python -r requirements.txt
  venv/bin/python -I build_fonts.py --work WORKDIR            # everything; needs gcc
  venv/bin/python -I build_fonts.py --work WORKDIR --pin      # rewrite sources.lock.json after changing faces.py

WORKDIR gets  src/ (downloads, one directory each)  ttf/  fonts.bin (TrueType)  fonts-compact.bin (same shapes, 20 % smaller,
              needs no TrueType parser)  fonts.json  NOTICE-fonts.txt  licenses/  coverage.bin
"""
import argparse, array, concurrent.futures as cf, ctypes, hashlib, io, json, logging, math, os, pathlib, struct, subprocess, sys, time
import unicodedata, urllib.parse, urllib.request, zipfile, zlib
HERE = pathlib.Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))
import numpy as np
import pathops
from fontTools import subset
from fontTools.fontBuilder import FontBuilder
from fontTools.ttLib import TTFont, newTable
from fontTools.ttLib.tables._c_m_a_p import CmapSubtable
from fontTools.ttLib.tables._g_l_y_f import Glyph, GlyphCoordinates
from fontTools.ttLib.tables._k_e_r_n import KernTable_format_0
from fontTools.ttLib.tables.ttProgram import Program
from fontTools.varLib import instancer
import charsets as cs
import faces as F

logging.getLogger("fontTools").setLevel(logging.ERROR)
LOCK = HERE / "sources.lock.json"

# ------------------------------------------------------------------ sources
def url_of(src):
    kind, path = src
    if kind == "gf": return f"https://raw.githubusercontent.com/google/fonts/{F.GF_COMMIT}/{urllib.parse.quote(path)}"
    if kind == "pixelmplus": return f"https://raw.githubusercontent.com/itouhiro/PixelMplus/{F.PIXELMPLUS_COMMIT}/{urllib.parse.quote(path)}"
    if kind == "msym": return f"https://raw.githubusercontent.com/google/material-design-icons/{F.MSYM_COMMIT}/{urllib.parse.quote(path)}"
    if kind == "stb": return f"https://raw.githubusercontent.com/nothings/stb/{F.STB_COMMIT}/{path}"
    if kind == "dseg": return F.DSEG_URL
    raise ValueError(kind)

class Sources:
    def __init__(self, work, pin):
        self.dir = work / "src"; self.pin = pin
        self.lock = {} if pin or not LOCK.exists() else json.loads(LOCK.read_text())
        self.seen = {}
    def fetch(self, key, src):
        dst = self.dir / key
        if not dst.exists():
            dst.parent.mkdir(parents=True, exist_ok=True)
            for n in range(4):
                try:
                    data = urllib.request.urlopen(url_of(src), timeout=180).read(); break
                except OSError:
                    if n == 3: raise
                    time.sleep(2 * n + 1)
            tmp = dst.with_name(dst.name + ".part"); tmp.write_bytes(data); tmp.rename(dst)
        h = hashlib.sha256(dst.read_bytes()).hexdigest(); self.seen[key] = h
        if not self.pin and self.lock.get(key) != h:
            raise SystemExit(f"{key}: sha256 {h} is not the pinned {self.lock.get(key)}")
        return dst
    def path(self, src):
        if src[0] == "dseg":
            z = self.fetch("dseg/fonts-DSEG_v046.zip", src); dst = self.dir / "dseg-files" / src[1]
            if not dst.exists():
                dst.parent.mkdir(parents=True, exist_ok=True)
                dst.write_bytes(zipfile.ZipFile(z).read("fonts-DSEG_v046/" + src[1]))
            return dst
        return self.fetch(f"{src[0]}/{src[1]}", src)

# ------------------------------------------------------------------ outline optimiser (C)
_lib = None
def lib(work):
    global _lib
    if _lib is None:
        so = work / "fontopt.so"; c = HERE / "fontopt.c"
        if not so.exists() or so.stat().st_mtime < c.stat().st_mtime:
            tmp = work / f"fontopt.{os.getpid()}.so"
            subprocess.run(["gcc", "-O3", "-ffast-math", "-Wall", "-Wno-misleading-indentation", "-shared", "-fPIC", str(c), "-o", str(tmp), "-lm"], check=True)
            tmp.rename(so)
        _lib = ctypes.CDLL(str(so)); _lib.fontopt_glyph.restype = ctypes.c_int; _lib.fontopt_ink.restype = ctypes.c_double
    return _lib

def refit(L, g, scale, tol):
    """g = (coords, on, ends) in source units; tol in target units"""
    co, on, en = g; n = len(co)
    if not n: return (), (), ()
    cap = 14 * n + 64
    xy = (ctypes.c_double * (2 * n))(*[v for p in co for v in p]); f = (ctypes.c_ubyte * n)(*[x & 1 for x in on]); e = (ctypes.c_int * len(en))(*en)
    oxy = (ctypes.c_int * (2 * cap))(); oon = (ctypes.c_ubyte * cap)(); oe = (ctypes.c_int * (len(en) + 1))(); nc = ctypes.c_int()
    k = L.fontopt_glyph(xy, f, e, len(en), ctypes.c_double(scale), ctypes.c_double(tol), ctypes.c_double(.6), 1, ctypes.c_double(.14), oxy, oon, oe, ctypes.byref(nc))
    return tuple((oxy[2 * i], oxy[2 * i + 1]) for i in range(k)), tuple(oon[:k]), tuple(oe[:nc.value])

LINES = 1500
def ink(L, g, lines=LINES):
    """(area filled with non-zero winding, signed outline area); equal and negative for a clean clockwise outline"""
    co, on, en = g; n = len(co)
    if not n: return 0., 0.
    sm = ctypes.c_double(); r = L.fontopt_ink((ctypes.c_double * (2 * n))(*[v for p in co for v in p]), (ctypes.c_ubyte * n)(*on), (ctypes.c_int * len(en))(*en), len(en), lines, ctypes.byref(sm)); return r, sm.value

def to_path(g, k=1.0, whole=False):
    p = pathops.Path(); pen = p.getPen(); co, on, ends = g; s = 0; f = (lambda v: (round(v[0] * k), round(v[1] * k))) if whole else (lambda v: (v[0] * k, v[1] * k))
    for e in ends:
        P = [(f(co[i]), on[i]) for i in range(s, e + 1)]; s = e + 1
        j = next((i for i, q in enumerate(P) if q[1]), None)
        if j is None: pen.qCurveTo(*[q[0] for q in P], None); pen.closePath(); continue
        P = P[j:] + P[:j]; pen.moveTo(P[0][0]); off = []
        for q, o in P[1:] + P[:1]:
            if not o: off.append(q)
            elif off: pen.qCurveTo(*off, q); off = []
            else: pen.lineTo(q)
        pen.closePath()
    return p

def from_path(p, k=1.0):
    co, on, ends = [], [], []
    for part in p.contours:
        c = []
        for verb, a in part:
            n = verb.name
            if n in ("MOVE", "LINE"): c.append((a[0], 1))
            elif n == "QUAD": c += [(a[0], 0), (a[1], 1)]
            elif n != "CLOSE": raise ValueError(n)
        if len(c) > 1 and c[0][0] == c[-1][0] and c[-1][1]: c.pop()
        if len(c) < 2: continue
        co += [(q[0] / k, q[1] / k) for q, _ in c]; on += [o for _, o in c]; ends.append(len(co) - 1)
    return tuple(co), tuple(on), tuple(ends)

def reverse(g):
    co, on, ends = g; a, b, s = [], [], 0
    for e in ends: a += co[s:e + 1][::-1]; b += on[s:e + 1][::-1]; s = e + 1
    return tuple(a), tuple(b), tuple(ends)

def clean(L, g, who=""):
    """no overlaps, outer contours clockwise, holes the other way; skia is retried at other scales until the area agrees"""
    want, sm = ink(L, g)
    if not want: return g
    x0, y0, x1, y1 = bbox(g); slack = 1.5 * (y1 - y0) / LINES * (x1 - x0)   # what the scan lines cannot see
    ok = lambda x: abs(abs(ink(L, x)[1]) - want) <= .002 * want + slack
    best = None
    if abs(abs(sm) - want) <= slack: best = g          # already clean
    for k, whole in ((1, False), (1, True), (8, False), (8, True), (64, False), (.5, True), (3.7, False)):
        if best: break
        try: r = from_path(pathops.simplify(to_path(g, k, whole), fix_winding=True, keep_starting_points=False, clockwise=True), k)
        except (pathops.PathOpsError, ValueError): continue
        if r[0] and ok(r): best = r
    if best is None: print(f"  could not remove the overlaps of {who}"); best = g
    return reverse(best) if ink(L, best)[1] > 0 else best

# ------------------------------------------------------------------ reading a source font
class Src:
    """static instance of a source font, reduced to the wanted characters"""
    def __init__(self, path, axes, cps, digits=()):
        f = TTFont(path, lazy=True); cm = f.getBestCmap()
        if "fvar" in f:
            loc = {a.axisTag: a.defaultValue for a in f["fvar"].axes}; loc.update(axes or {})
        else: loc = None
        self.loc = loc; self.have = {c for c in cps if ord(c) in cm}
        remap = self._digits(f, digits) if digits else {}
        o = subset.Options(); o.hinting = False; o.layout_features = []; o.name_IDs = []; o.glyph_names = False; o.notdef_outline = True
        o.drop_tables += ["GSUB", "GPOS", "GDEF", "BASE", "JSTF", "vhea", "vmtx", "VORG", "DSIG", "gasp", "STAT", "MATH", "kern", "meta", "COLR", "CPAL", "SVG ", "MVAR"]
        for t in f["cmap"].tables:
            if t.isUnicode():
                for c, g in remap.items(): t.cmap[c] = g
        s = subset.Subsetter(o); s.populate(unicodes=[ord(c) for c in self.have]); s.subset(f)
        if loc: f = instancer.instantiateVariableFont(f, loc, inplace=True)
        b = io.BytesIO(); f.save(b); b.seek(0); f = TTFont(b)
        self.name = pathlib.Path(path).name; self.f = f; self.upem = f["head"].unitsPerEm; self.cm = f.getBestCmap()
    @staticmethod
    def _digits(f, feats):
        out = {}; cm = f.getBestCmap(); gs = f["GSUB"].table if "GSUB" in f else None
        for feat in feats:
            if gs is None: break
            for r in gs.FeatureList.FeatureRecord:
                if r.FeatureTag != feat: continue
                for i in r.Feature.LookupListIndex:
                    for st in gs.LookupList.Lookup[i].SubTable:
                        st = getattr(st, "ExtSubTable", st); m = getattr(st, "mapping", None)
                        if not m: continue
                        for c in range(0x30, 0x3A):
                            g = out.get(c, cm[c])
                            if g in m: out[c] = m[g]
                break
        return out
    def glyph(self, ch):
        gn = self.cm[ord(ch)]; gl = self.f["glyf"]; adv = self.f["hmtx"][gn][0]
        if gl[gn].numberOfContours == 0: return adv, ((), (), ())
        c, e, fl = gl[gn].getCoordinates(gl)[:3]
        return adv, clean(_lib, (tuple(map(tuple, c)), tuple(x & 1 for x in fl), tuple(e)), f"{self.name} {ch} U+{ord(ch):04X}")

def rnd(v): return int(math.floor(v + .5))

def shift(g, dx, dy=0):
    return tuple((x + dx, y + dy) for x, y in g[0]), g[1], g[2]

# ------------------------------------------------------------------ writing a minimal TrueType file
def mkglyph(co, on, ends):
    g = Glyph(); g.numberOfContours = len(ends)
    if not ends: return g
    g.coordinates = GlyphCoordinates(co); g.flags = array.array("B", on); g.endPtsOfContours = list(ends)
    g.program = Program(); g.program.fromBytecode(b""); return g

def tofu(em):
    u = em / 512; o = [rnd(v * u) for v in (40, 0, 260, 370)]; i = [rnd(v * u) for v in (66, 26, 234, 344)]
    return rnd(300 * u), (((o[0], o[1]), (o[0], o[3]), (o[2], o[3]), (o[2], o[1]), (i[0], i[1]), (i[2], i[1]), (i[2], i[3]), (i[0], i[3])), (1,) * 8, (3, 7))

def write_ttf(path, glyphs, upem, asc, desc, kern=None):
    """glyphs: {char: (advance, (coords, on, ends))}; equal shapes share one glyph. Returns {char: gid}"""
    key = {}; rep = {}
    for c in sorted(glyphs):
        rep[c] = key.setdefault(glyphs[c], c)
    reps = sorted(set(rep.values()), key=lambda c: (glyphs[c][0] == upem and ord(c) >= 0x2000, ord(c)))  # full-width last: one shared hmtx advance
    names = {c: f"g{i + 1}" for i, c in enumerate(reps)}
    order = [".notdef"] + [names[c] for c in reps]
    fb = FontBuilder(upem, isTTF=True); fb.setupGlyphOrder(order)
    t = CmapSubtable.newSubtable(12 if max(map(ord, glyphs)) > 0xFFFF else 4); t.platformID = 3; t.platEncID = 10 if t.format == 12 else 1; t.language = 0
    t.cmap = {ord(c): names[r] for c, r in rep.items()}
    fb.font["cmap"] = cm = newTable("cmap"); cm.tableVersion = 0; cm.tables = [t]
    nd = tofu(upem); gl = {".notdef": mkglyph(*nd[1])}; hm = {".notdef": nd[0]}
    for c in reps: gl[names[c]] = mkglyph(*glyphs[c][1]); hm[names[c]] = glyphs[c][0]
    fb.setupGlyf(gl)
    g = fb.font["glyf"]; m = {}
    for n in order: m[n] = (hm[n], g[n].xMin if g[n].numberOfContours else 0)  # FreeType shifts an outline whose lsb is not xMin
    fb.setupHorizontalMetrics(m); fb.setupHorizontalHeader(ascent=asc, descent=desc)
    f = fb.font; f["head"].created = f["head"].modified = 0; f["head"].fontRevision = 1.0; f.recalcTimestamp = False
    if kern:
        k = KernTable_format_0(); k.coverage = 1; k.version = 0; k.tupleIndex = None; k.kernTable = {(names[rep[a]], names[rep[b]]): v for (a, b), v in kern.items() if a in rep and b in rep}
        f["kern"] = kt = newTable("kern"); kt.version = 0; kt.kernTables = [k]
    for tag in ("post", "name", "OS/2"):
        if tag in f: del f[tag]
    path.parent.mkdir(parents=True, exist_ok=True); f.save(path)
    gid = {n: i for i, n in enumerate(order)}
    return {c: gid[names[r]] for c, r in rep.items()}

def kerning(path, loc, upem, chars, limit=120, least=.024):
    """strongest pairs of letters and punctuation, taken from GPOS/kern with HarfBuzz; digits stay tabular"""
    import uharfbuzz as hb
    face = hb.Face(hb.Blob.from_file_path(str(path))); font = hb.Font(face); u = face.upem
    if loc: font.set_variations(loc)
    pool = [c for c in sorted(chars & cs.ASCII) if not c.isdigit() and c != " "]
    def width(s, on):
        b = hb.Buffer(); b.add_str(s); b.guess_segment_properties(); hb.shape(font, b, {"kern": on, "liga": False, "clig": False, "calt": False, "dlig": False}); return sum(p.x_advance for p in b.glyph_positions), len(b.glyph_infos)
    out = {}
    for a in pool:
        for b in pool:
            w, n = width(a + b, True)
            if n != 2: continue
            d = (w - width(a + b, False)[0]) / u
            if abs(d) >= least: out[a, b] = d
    letters = lambda p: (p[0].isalpha() and p[1].isalpha()) or p[1] in ".,:-" or p[0] in "'\"-"
    best = sorted((p for p in out if letters(p)), key=lambda p: (-abs(out[p]), p))[:limit]
    return {p: max(-127, min(127, rnd(out[p] * upem))) for p in best}   # one signed byte in the compact pack

# ------------------------------------------------------------------ measuring
def inside_runs(g, y):
    """ink runs [x0, x1] of an outline on a horizontal line (non-zero winding), for stem widths"""
    co, on, ends = g; xs = []; s = 0
    for e in ends:
        P = [(co[i], on[i]) for i in range(s, e + 1)]; s = e + 1; full = []
        for i, (p, o) in enumerate(P):
            full.append(p) if o else None
            q, qo = P[(i + 1) % len(P)]
            if not o:
                a = full[-1] if full else P[i - 1][0]; b = q if qo else ((p[0] + q[0]) / 2, (p[1] + q[1]) / 2)
                full += [(((1 - t) ** 2 * a[0] + 2 * t * (1 - t) * p[0] + t * t * b[0]), ((1 - t) ** 2 * a[1] + 2 * t * (1 - t) * p[1] + t * t * b[1])) for t in (.25, .5, .75)] + ([] if qo else [b])
        for a, b in zip(full, full[1:] + full[:1]):
            if (a[1] <= y) != (b[1] <= y): xs.append((a[0] + (y - a[1]) * (b[0] - a[0]) / (b[1] - a[1]), 1 if b[1] > a[1] else -1))
    xs.sort(); out = []; w = 0; st = 0
    for x, d in xs:
        if w == 0: st = x
        w += d
        if w == 0: out.append((st, x))
    return out

def bbox(g):
    c = g[0]; return (min(p[0] for p in c), min(p[1] for p in c), max(p[0] for p in c), max(p[1] for p in c)) if c else (0, 0, 0, 0)

def measure(glyphs, upem):
    h = bbox(glyphs["H"][1]) if "H" in glyphs and glyphs["H"][1][0] else (0, 0, 0, rnd(.7 * upem))
    x = bbox(glyphs["x"][1]) if "x" in glyphs and glyphs["x"][1][0] else (0, 0, 0, rnd(.5 * upem))
    st = 0
    for c in "lI1H":
        if c in glyphs and glyphs[c][1][0]:
            r = inside_runs(glyphs[c][1], .4 * h[3] + .37)
            if r: st = rnd(r[0][1] - r[0][0]); break
    dw = max((glyphs[c][0] for c in "0123456789" if c in glyphs), default=0)
    return dict(cap=h[3], xheight=x[3], stem=st, digit_w=dw)

# ------------------------------------------------------------------ building one face
def build_face(a):
    face, path, more, work = a; L = lib(work); t0 = time.time(); U = face.upem
    s = Src(path, face.axes, face.chars, face.digits); scale = U / s.upem; glyphs = {}
    fine = face.tol_text or face.tol
    def add(src, chars, sc):
        todo = [(c, *src.glyph(c)) for c in sorted(chars & src.have) if c not in glyphs]
        with cf.ThreadPoolExecutor(8) as ex:  # the optimiser runs outside the GIL
            for (c, adv, _), r in zip(todo, ex.map(lambda t: refit(L, t[2], sc, (face.tol if ord(t[0]) >= 0x3400 and face.tol_text else fine) * U), todo)): glyphs[c] = (rnd(adv * sc), r)
    add(s, face.chars, scale)
    for p, chars, axes, k in more: q = Src(p, axes, chars); add(q, chars, U / q.upem * k)
    hh = s.f["hhea"]; asc, desc = rnd(hh.ascent * scale), rnd(hh.descent * scale)
    kern = kerning(path, s.loc, U, set(glyphs)) if face.kern else None
    out = work / "ttf" / f"{face.id}.ttf"; gid = write_ttf(out, glyphs, U, asc, desc, kern)
    m = measure(glyphs, U); m.update(id=face.id, ascent=asc, descent=desc, upem=U, glyphs=max(gid.values()) + 1, bytes=out.stat().st_size, chars="".join(sorted(gid)), kern=len(kern or ()), missing="".join(sorted(cs.ASCII - set(gid))), secs=round(time.time() - t0, 1))
    return m

# ------------------------------------------------------------------ symbols, emoji, icons
def build_symbols(work, S, have):
    """what the Japanese main face lacks, first source wins"""
    L = lib(work); U = 512; want = (cs.ARROWS | cs.MATH | cs.LETTERLIKE | cs.UNITS | cs.GEO | cs.CIRCLED | cs.MISC | cs.KAOMOJI | cs.BLOCK | cs.KANA | set("‣․⁄₿฿₽")) - have; glyphs = {}; asc = desc = 0
    for src in F.SYMBOL_PARTS:
        p = S.path(src); s = Src(p, {"wght": 500}, want - set(glyphs)); sc = U / s.upem
        if not asc: asc, desc = rnd(s.f["hhea"].ascent * sc), rnd(s.f["hhea"].descent * sc)
        for c in sorted(s.have - set(glyphs)):
            adv, g = s.glyph(c); glyphs[c] = (rnd(adv * sc), refit(L, g, sc, .002 * U))
    out = work / "ttf" / "symbols.ttf"; gid = write_ttf(out, glyphs, U, asc, desc)
    return dict(id="symbols", ascent=asc, descent=desc, upem=U, cap=rnd(.714 * U), xheight=rnd(.53 * U), stem=0, digit_w=0, glyphs=max(gid.values()) + 1, bytes=out.stat().st_size, chars="".join(sorted(gid)), missing="")

def build_emoji(work, S):
    L = lib(work); U = 512; want = set(cs.EMOJI) - {"\n"}; solid = set(cs.EMOJI_ALIAS.values()); chars = {cs.EMOJI_ALIAS.get(c, c) for c in want}
    s = Src(S.path(F.EMOJI_SRC), {"wght": 700}, chars); sc = U / s.upem; glyphs = {}
    for c in sorted(s.have): adv, g = s.glyph(c); glyphs[c] = (rnd(adv * sc), refit(L, g, sc, .004 * U))
    # solid shapes for the coloured hearts, circles and squares: Noto Emoji hatches them, a tint does the job better
    box = glyphs["⭐"]; W = box[0]; cx = W / 2; b = bbox(glyphs["⬛"][1]) if "⬛" in glyphs else (40, -40, W - 40, W - 80); cy = (b[1] + b[3]) / 2; r = (b[3] - b[1]) / 2
    h = Src(S.path(F.SYMBOL_PARTS[0]), None, {"❤", "⚫"}); adv, g = h.glyph("❤"); hb = bbox(g); k = 2 * r * 1.02 / (hb[2] - hb[0]) if "❤" in h.have else 1
    co = tuple(((x - (hb[0] + hb[2]) / 2) * k + cx, (y - (hb[1] + hb[3]) / 2) * k + cy) for x, y in g[0])
    glyphs["❤"] = (W, refit(L, (co, g[1], g[2]), 1.0, .002 * U))
    # circle: eight off-curve corners of an octagon, seven of the on-curve points are implied; clockwise
    R = r / math.cos(math.pi / 8); C = [(rnd(cx + R * math.cos(-math.pi / 4 * i)), rnd(cy + R * math.sin(-math.pi / 4 * i))) for i in range(8)]
    glyphs["⚫"] = (W, ((((C[0][0] + C[1][0]) // 2, (C[0][1] + C[1][1]) // 2), *C[1:], C[0]), (1,) + (0,) * 8, (8,)))
    r2 = r * .93; sq = ((rnd(cx - r2), rnd(cy - r2)), (rnd(cx - r2), rnd(cy + r2)), (rnd(cx + r2), rnd(cy + r2)), (rnd(cx + r2), rnd(cy - r2))); glyphs["⬛"] = (W, (sq, (1,) * 4, (3,)))
    for c in want:
        t = cs.EMOJI_ALIAS.get(c)
        if t in glyphs and c != t: glyphs[c] = glyphs[t]
    glyphs = {c: g for c, g in glyphs.items() if c in want or c in solid}
    # tints need their own glyph id per colour, so tinted copies are cmap entries looked up by code point, not by glyph
    out = work / "ttf" / "emoji.ttf"; hh = s.f["hhea"]; asc, desc = rnd(hh.ascent * sc), rnd(hh.descent * sc); gid = write_ttf(out, glyphs, U, asc, desc)
    tint = {}
    for i, t in cs.TINT.items():
        for c in t:
            if c in gid: tint.setdefault(c, i)
    cps = sorted(gid, key=ord); blob = struct.pack("<HH", len(cps), len(cs.PALETTE)) + b"".join(bytes.fromhex(p[1:]) + b"\0" if p != "-" else b"\0\0\0\0" for p in cs.PALETTE)
    blob += b"".join(struct.pack("<I", ord(c) | tint.get(c, 0) << 24) for c in cps)
    return dict(id="emoji", ascent=asc, descent=desc, upem=U, cap=rnd(.7 * U), xheight=rnd(.5 * U), stem=0, digit_w=0, glyphs=max(gid.values()) + 1, bytes=out.stat().st_size, chars="".join(cps), missing="", extra=blob, untinted="".join(c for c in cps if c not in tint))

def build_icons(work, S):
    L = lib(work); U = 512; names = dict(l.split() for l in S.path(("msym", "variablefont/MaterialSymbolsRounded[FILL,GRAD,opsz,wght].codepoints")).read_text().splitlines() if l.strip())
    cp = {n: chr(int(names[n], 16)) for n in cs.ICONS}
    s = Src(S.path(("msym", "variablefont/MaterialSymbolsRounded[FILL,GRAD,opsz,wght].ttf")), {"FILL": 1, "wght": 500, "GRAD": 0, "opsz": 24}, set(cp.values())); sc = U / s.upem; glyphs = {}
    for c in sorted(s.have): adv, g = s.glyph(c); glyphs[c] = (rnd(adv * sc), refit(L, g, sc, .0025 * U))
    out = work / "ttf" / "icons.ttf"; hh = s.f["hhea"]; asc, desc = rnd(hh.ascent * sc), rnd(hh.descent * sc); gid = write_ttf(out, glyphs, U, asc, desc)
    ns = sorted(cp, key=lambda n: n.encode()); pool = b""; idx = b""
    for n in ns: idx += struct.pack("<HH", len(pool), gid[cp[n]]); pool += n.encode() + b"\0"
    return dict(id="icons", ascent=asc, descent=desc, upem=U, cap=U, xheight=U, stem=0, digit_w=0, glyphs=max(gid.values()) + 1, bytes=out.stat().st_size, chars="".join(sorted(gid)), missing="", extra=struct.pack("<HH", len(ns), 0) + idx + pool, names=ns)

# ------------------------------------------------------------------ pixel faces: recover the bitmap behind the outlines
def polygons(gl, gn):
    if gl[gn].numberOfContours == 0: return []
    c, e, fl = gl[gn].getCoordinates(gl)[:3]; out = []; s = 0
    for k in e: out.append([tuple(p) for p in c[s:k + 1]]); s = k + 1
    return out

def sample(polys, X, Y):
    gx, gy = np.meshgrid(X, Y); w = np.zeros(gx.shape, int)
    for P in polys:
        for (x0, y0), (x1, y1) in zip(P, P[1:] + P[:1]):
            if y0 == y1: continue
            lo, hi = min(y0, y1), max(y0, y1); m = (gy >= lo) & (gy < hi); xi = x0 + (gy - y0) * (x1 - x0) / (y1 - y0); w += np.where(m & (xi > gx), 1 if y1 > y0 else -1, 0)
    return w != 0

def trace(bits):
    """outline of a boolean cell image (row 0 = top) as clockwise contours, y up, bottom row = y 0..1; diagonal neighbours stay separate"""
    H, W = bits.shape; on = lambda x, y: 0 <= x < W and 0 <= y < H and bits[H - 1 - y, x]; seen = set(); out = []
    for y in range(H):
        for x in range(W):
            if not (on(x, y) and not on(x - 1, y)) or (x, y) in seen: continue
            px, py, d = x, y, 0; c = []          # walk with the ink on the right; d: 0 up, 1 right, 2 down, 3 left
            while True:
                if d == 0:
                    if (px, py) in seen: break
                    seen.add((px, py))
                nx, ny = (px, py + 1) if d == 0 else (px + 1, py) if d == 1 else (px, py - 1) if d == 2 else (px - 1, py)
                # cells ahead of the new vertex: right-hand and left-hand
                r, l = {0: ((nx, ny), (nx - 1, ny)), 1: ((nx, ny - 1), (nx, ny)), 2: ((nx - 1, ny - 1), (nx, ny - 1)), 3: ((nx - 1, ny), (nx - 1, ny - 1))}[d]
                nd = (d + 1) % 4 if not on(*r) else (d + 3) % 4 if on(*l) else d
                if nd != d: c.append((nx, ny))
                px, py, d = nx, ny, nd
                if (px, py) == (x, y) and d == 0: break
            out.append(c)
    return out

def build_cells(work, id, path, pitch, oy, rows, base, em, text, origins):
    """1-bit cells: <count, cell w, cell h, rows above baseline, em, bytes per glyph, half advance, number of half-width glyphs> codes, bits"""
    f = TTFont(path); cm = f.getBestCmap(); gl = f["glyf"]; hm = f["hmtx"]; half, full = {}, {}; ttf = {}
    for c in sorted(text):
        if ord(c) not in cm or ord(c) > 0xFFFF: continue
        gn = cm[ord(c)]; adv = rnd(hm[gn][0] / pitch); P = polygons(gl, gn); ox = origins[0]
        if adv <= 0: continue
        if len(origins) > 1 and P:  # glyphs sit on one of several grids: take the one most x coordinates agree with
            xs = [x for p in P for x, _ in p]; ox = min(origins, key=lambda o: sum(min((x - o) % pitch, (o - x) % pitch, 5) for x in xs))
        n = em if adv > em // 2 else em // 2; b = sample(P, ox + pitch * (np.arange(em) + .5), oy + pitch * (np.arange(rows)[::-1] + .5)) if P else np.zeros((rows, em), bool)
        (half if n < em else full)[c] = b
        k = max(1, 32 // em * 2 if em < 16 else 1); u = k
        cont = trace(b); co, on, ends = [], [], []
        for q in cont: co += [(x * u, (y - (rows - base)) * u) for x, y in q]; on += [1] * len(q); ends.append(len(co) - 1)
        ttf[c] = (n * u, (tuple(co), tuple(on), tuple(ends)))
    codes = sorted(half, key=ord) + sorted(full, key=ord); stride = (em * rows + 7) // 8; bits = b""
    for c in codes: bits += np.packbits((half.get(c) if c in half else full[c]).ravel()).tobytes().ljust(stride, b"\0")
    blob = struct.pack("<HBBBBBBHH", len(codes), em, rows, base, em, stride, em // 2, len(half), 0) + b"".join(struct.pack("<H", ord(c)) for c in codes) + bits
    u = max(1, 32 // em * 2 if em < 16 else 1); out = work / "ttf" / f"{id}.ttf"; write_ttf(out, ttf, em * u, base * u, -(rows - base) * u)
    (work / "ttf" / f"{id}.cells").write_bytes(blob)
    H = half.get("H"); cap = int(H.any(1).sum()) if H is not None else em * 7 // 10; X = half.get("x"); xh = int(X.any(1).sum()) if X is not None else em // 2
    return dict(id=id, ascent=base, descent=-(rows - base), upem=em, cap=cap, xheight=xh, stem=1, digit_w=em // 2, glyphs=len(codes), bytes=len(blob), ttf_bytes=out.stat().st_size, chars="".join(codes), missing="".join(sorted(cs.ASCII - set(codes))))

# ------------------------------------------------------------------ packed outlines (format 2): the same shapes without the TrueType overhead
def triplet(dx, dy, on):
    """one point as in the WOFF2 glyf transform: flag byte (bit 7 = off-curve, 7-bit magnitude/sign class) + 1 to 4 bytes"""
    ax, ay = abs(dx), abs(dy); sx, sy = int(dx >= 0), int(dy >= 0); f = 0 if on else 128; xy = sx | sy << 1
    if dx == 0 and ay < 1280: return bytes((f + ((ay & 0xF00) >> 7) + sy, ay & 255))
    if dy == 0 and ax < 1280: return bytes((f + 10 + ((ax & 0xF00) >> 7) + sx, ax & 255))
    if 0 < ax < 65 and 0 < ay < 65: return bytes((f + 20 + ((ax - 1) & 0x30) + (((ay - 1) & 0x30) >> 2) + xy, ((ax - 1) & 15) << 4 | (ay - 1) & 15))
    if 0 < ax < 769 and 0 < ay < 769: return bytes((f + 84 + 12 * (((ax - 1) & 0x300) >> 8) + (((ay - 1) & 0x300) >> 6) + xy, (ax - 1) & 255, (ay - 1) & 255))
    if ax < 4096 and ay < 4096: return bytes((f + 120 + xy, ax >> 4, (ax & 15) << 4 | ay >> 8, ay & 255))
    return bytes((f + 124 + xy, ax >> 8, ax & 255, ay >> 8, ay & 255))

def packed(path):
    """codes u16[n], offsets u24[n], kerning {left, right, value}[k], glyph data: advance, contour count, points per contour, triplets"""
    f = TTFont(path); gl = f["glyf"]; hm = f["hmtx"]; cm = f.getBestCmap(); upem = f["head"].unitsPerEm; data = bytearray(); at = {}
    def emit(gn):
        if gn in at: return at[gn]
        at[gn] = o = len(data); g = gl[gn]; a = hm[gn][0]; data.extend(b"\0" if a == upem else bytes(((a >> 8) + 1, a & 255))); n = max(g.numberOfContours, 0); data.append(n)
        if n:
            s = 0
            for e in g.endPtsOfContours: k = e - s + 1; s = e + 1; data.extend(bytes((255,)) * (k // 255) + bytes((k % 255,)))
            x = y = 0
            for (u, v), fl in zip(g.coordinates, g.flags): data.extend(triplet(u - x, v - y, fl & 1)); x, y = u, v
        return o
    emit(".notdef"); high = max(cm) > 0xFFFF; cps = sorted(cm); code = lambda c: c if c < 0x10000 else 0xF000 | c & 0xFFF
    if high and any(0xF000 <= c < 0x10000 or c >= 0x20000 for c in cps): raise SystemExit(f"{path}: code points do not fit the packed table")
    cps.sort(key=code); off = [emit(cm[c]) for c in cps]; back = {}
    for c, g in cm.items(): back.setdefault(g, []).append(c)
    kern = sorted((a, b, v) for (l, r), v in (f["kern"].kernTables[0].kernTable.items() if "kern" in f else ()) for a in back[l] for b in back[r] if a < 128 and b < 128)
    head = struct.pack("<HHIB3x", len(cps), len(kern), 12 + 5 * len(cps) + 3 * len(kern), high)
    return head + b"".join(struct.pack("<H", code(c)) for c in cps) + b"".join(struct.pack("<I", o)[:3] for o in off) + b"".join(struct.pack("<BBb", a, b, max(-128, min(127, v))) for a, b, v in kern) + bytes(data)

# ------------------------------------------------------------------ pack
def norm(name):
    """CSS family names compare without case, spaces, hyphens, underscores and dots"""
    return "".join(chr(ord(c) + 32) if "A" <= c <= "Z" else c for c in unicodedata.normalize("NFC", name) if c not in " -_.　")

def pack(out, recs, blobs, aliases):
    """header, face records, alias records, string pool, face data; all little endian"""
    ids = [r["id"] for r in recs]; pool = b""; al = []
    for name in sorted(aliases, key=lambda n: n.encode()):
        face, w = aliases[name]; al.append((len(pool), ids.index(face), w // 100)); pool += name.encode() + b"\0"
    off = 32 + 64 * len(recs) + 4 * len(al); pool_off = off; off = (off + len(pool) + 15) & ~15; data = b""; tab = b""
    for r in recs:
        b = blobs[r["id"]]; data += b"\0" * (-len(data) % 16); o = off + len(data); data += b; x = 0
        if r.get("extra"): data += b"\0" * (-len(data) % 4); x = off + len(data); data += r["extra"]
        tab += struct.pack("<16sIIBBBBHHHhhhhHBBHHHI8x", r["id"].encode(), o, len(b), r["format"], ids.index(r["jp"]), ids.index(r["bold"]) if r["bold"] else 255, 0, r["flags"], r["weight"], r["upem"], r["ascent"], r["descent"], r["cap"], r["xheight"], r["digit_w"], r["grid"], r["emb"][1], r["emb"][0], r["stem"], r["glyphs"], x)
    body = tab + b"".join(struct.pack("<HBB", *a) for a in al) + pool; body += b"\0" * (off - 32 - len(body)) + data
    head = struct.pack("<4sHHIIIII4x", b"LFP1", 1, len(recs), 32 + len(body), 32, 32 + len(tab), len(al), zlib.crc32(body))
    out.write_bytes(head + body); return len(head + body), len(tab), 4 * len(al) + len(pool)

# ------------------------------------------------------------------ licences
def licences(work, S):
    d = work / "licenses"; d.mkdir(exist_ok=True); lines = []; full = {}
    def one(id, src, lic, kind):
        t = S.path(lic).read_text(encoding="utf-8", errors="replace"); (d / f"{id}.txt").write_text(t, encoding="utf-8")
        cp = " ".join(l.strip() for l in t.splitlines()[:6] if "opyright" in l or "Reserved" in l) if kind != "Apache-2.0" else ""
        lines.append(f"{id:14s} {src[1].split('/')[-1]:44s} {kind:10s} {cp}"); full.setdefault(kind, t)
    for f in F.FACES:
        k, p = f.src
        if k == "gf": one(f.id, f.src, ("gf", str(pathlib.PurePosixPath(p).parent / ("OFL.txt" if p.startswith("ofl") else "LICENSE.txt"))), "OFL-1.1" if p.startswith("ofl") else "Apache-2.0")
        else: one(f.id, f.src, ("dseg", "DSEG-LICENSE.txt"), "OFL-1.1")
        for m in f.more: one(f.id + "+", m[0], ("gf", str(pathlib.PurePosixPath(m[0][1]).parent / "OFL.txt")), "OFL-1.1")
    for i, s in enumerate(F.SYMBOL_PARTS): one(f"symbols-{i}", s, ("gf", str(pathlib.PurePosixPath(s[1]).parent / "OFL.txt")), "OFL-1.1")
    one("emoji", F.EMOJI_SRC, ("gf", "ofl/notoemoji/OFL.txt"), "OFL-1.1"); one("icons", ("msym", "MaterialSymbolsRounded.ttf"), ("msym", "LICENSE"), "Apache-2.0")
    one("jp-pixel12", ("pixelmplus", "PixelMplus12-Regular.ttf"), ("pixelmplus", "misc/mplus_bitmap_fonts/LICENSE_E"), "M+ FONTS"); one("jp-pixel16", ("gf", "DotGothic16-Regular.ttf"), ("gf", "ofl/dotgothic16/OFL.txt"), "OFL-1.1")
    ofl = full["OFL-1.1"]; ofl = ofl[ofl.index("This Font Software is licensed"):]
    note = ("Fonts in this pack\n==================\n\nEvery face is a modified version (subset, instanced, outlines re-fitted, renamed) of the font file named beside it.\n"
            "None of them is endorsed by its authors. The original names are used only to say where a face comes from and to match CSS requests.\n"
            f"Sources: google/fonts {F.GF_COMMIT}; keshikan/DSEG v0.46; itouhiro/PixelMplus {F.PIXELMPLUS_COMMIT};\ngoogle/material-design-icons {F.MSYM_COMMIT}.\n"
            "Kanji grades from KANJIDIC2 (EDRDG, CC BY-SA 4.0), frequency order from scriptin/kanji-frequency (CC BY 4.0).\n\n" + "\n".join(lines) +
            "\n\n\n---- SIL Open Font License 1.1 (all faces marked OFL-1.1) ----\n\n" + ofl + "\n\n---- M+ FONTS (jp-pixel12) ----\n\n" + full["M+ FONTS"] + "\n\n---- Apache License 2.0 (marker, icons) ----\n\n" + full["Apache-2.0"])
    (work / "NOTICE-fonts.txt").write_text(note, encoding="utf-8")

# ------------------------------------------------------------------ main
def main():
    ap = argparse.ArgumentParser(); ap.add_argument("--work", required=True); ap.add_argument("--pin", action="store_true"); ap.add_argument("--jobs", type=int, default=0); ap.add_argument("--only"); a = ap.parse_args()
    work = pathlib.Path(a.work).resolve(); work.mkdir(parents=True, exist_ok=True); S = Sources(work, a.pin); lib(work); t0 = time.time()
    fs = [f for f in F.FACES if not a.only or f.id in a.only.split(",")]
    with cf.ThreadPoolExecutor(8) as ex: list(ex.map(S.path, [f.src for f in fs if f.src[0] != "dseg"] + [m[0] for f in fs for m in f.more]))
    jobs = [(f, S.path(f.src), [(S.path(m[0]), m[1], m[2], m[3]) for m in f.more], work) for f in fs]
    res = {}
    with cf.ProcessPoolExecutor(a.jobs or os.cpu_count()) as ex:
        for m in ex.map(build_face, jobs): res[m["id"]] = m; print(f"{m['id']:14s} {m['bytes']:8d} B  {m['glyphs']:5d} glyphs  {m['kern']:3d} kern  {m['secs']:6.1f} s  no: {m['missing']}", flush=True)
    if a.only: return
    recs = []
    def rec(m, **k):
        d = dict(format=0, jp="jp-gothic", bold=None, flags=0, weight=400, grid=0, emb=(110, 70)); d.update(m); d.update(k); recs.append(d); return d
    for f in F.FACES: rec(res[f.id], jp=f.jp, bold=f.bold, flags=f.flags, weight=f.weight, emb=f.emb, grid={"arcade": 8, "tiny": 8}.get(f.id, 0))
    text = cs.MAIN_TEXT | cs.MAIN_KANJI | cs.BOX | cs.BLOCK
    p12 = build_cells(work, "jp-pixel12", S.path(("pixelmplus", "PixelMplus12-Regular.ttf")), 1000 / 12, -200, 13, 10, 12, text, (0,))
    p16 = build_cells(work, "jp-pixel16", S.path(F.gf("ofl/dotgothic16/DotGothic16-Regular.ttf")), 62.5, -90, 16, 14, 16, text, (31, 0))
    px = F.JP | F.PIXEL | F.MONO
    rec(p12, format=1, flags=px, grid=12, emb=(0, 0)); rec(p16, format=1, flags=px, grid=16, emb=(0, 0))
    sym = build_symbols(work, S, set(res["jp-gothic"]["chars"])); emo = build_emoji(work, S); ico = build_icons(work, S)
    rec(sym, flags=F.SYMBOLS); rec(emo, flags=F.EMOJI, emb=(0, 0)); rec(ico, flags=F.ICONS, emb=(0, 0))
    for m in (p12, p16, sym, emo, ico): print(f"{m['id']:14s} {m['bytes']:8d} B  {m['glyphs']:5d} glyphs" + (f"  (as TrueType {m['ttf_bytes']})" if "ttf_bytes" in m else "") + (f"  extra {len(m['extra'])}" if m.get("extra") else ""))
    aliases = {}
    def alias(names, id):
        for n in names:
            n, _, w = n.partition("="); k = norm(n)
            if k in aliases and aliases[k][0] != id: raise SystemExit(f"alias {n} is claimed by {aliases[k][0]} and {id}")
            aliases[k] = (id, int(w or 0))
    for f in F.FACES: alias([f.id] + f.aliases, f.id)
    for id, t in (("jp-pixel12", F.PIXEL12_ALIASES), ("jp-pixel16", F.PIXEL16_ALIASES), ("symbols", F.SYMBOL_ALIASES), ("emoji", F.EMOJI_ALIASES), ("icons", F.ICON_ALIASES)): alias([id] + [x.strip() for x in t.split(",")], id)
    blobs = {r["id"]: (work / "ttf" / (r["id"] + (".cells" if r["format"] else ".ttf"))).read_bytes() for r in recs}
    size, tab, al = pack(work / "fonts.bin", recs, blobs, aliases); licences(work, S)
    small = [dict(r, format=r["format"] or 2) for r in recs]; csize = pack(work / "fonts-compact.bin", small, {r["id"]: packed(work / "ttf" / (r["id"] + ".ttf")) if r["format"] == 2 else blobs[r["id"]] for r in small}, aliases)[0]
    # expected coverage for the C test: face index, count, code points
    (work / "coverage.bin").write_bytes(b"".join(struct.pack("<II", i, len(r["chars"])) + b"".join(struct.pack("<I", ord(c)) for c in r["chars"]) for i, r in enumerate(recs)))
    js = [{k: v for k, v in r.items() if k not in ("extra",)} for r in recs]; (work / "fonts.json").write_text(json.dumps(dict(size=size, faces=js, aliases={k: v for k, v in sorted(aliases.items())}), ensure_ascii=False, indent=1))
    if a.pin: S.path(("stb", "stb_truetype.h")); LOCK.write_text(json.dumps(dict(sorted(S.seen.items())), indent=1) + "\n")
    else: S.path(("stb", "stb_truetype.h"))
    print(f"\nfonts.bin {size} B = {size / 1e6:.3f} MB = {size / 1024:.1f} KiB; directory {tab} B, {len(aliases)} aliases {al} B; {time.time() - t0:.0f} s")
    print(f"fonts-compact.bin {csize} B = {csize / 1e6:.3f} MB = {csize / 1024:.1f} KiB (same shapes, format 2)")

if __name__ == "__main__": main()
