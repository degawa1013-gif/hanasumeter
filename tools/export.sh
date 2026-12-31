#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
# Copies what may be published into a new, empty folder, and refuses if anything in it looks private. It publishes nothing and touches no git repository.
#   [REPO=https://github.com/you/project] [GALLERY=screens.example.org] tools/export.sh /path/to/new/folder
# In the texts stand OWNER/REPO and https://GALLERY; with REPO and GALLERY they become the real addresses. Without REPO nothing can be published. Without GALLERY the texts say that the gallery isn't open yet:
#   <!--no gallery-->this is left without GALLERY<!--/--><!--gallery: this with it-->     and the same with "page", the installer page, which the first release puts online (REPO)
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${1:?where to? A folder that does not exist yet}"
[ ! -e "$OUT" ] || { echo "$OUT exists already" >&2; exit 1; }
mkdir -p "$OUT"
rsync -a --exclude='/community/*.sql' --exclude='/community/*.sqlite*' --exclude=managed_components --exclude='dependencies.lock*.old' --exclude=dev_signing_key.pem --exclude=__pycache__ --exclude='*.pyc' --exclude=PLAN.md --exclude=/tools/release_day.sh --exclude='*.proof.json' --exclude=screens.png --exclude=alert.png --exclude='*.bin.bak' --exclude='.git' --exclude=node_modules --exclude=.wrangler --exclude=.data --exclude=.dev.vars --exclude=community/public/fonts --exclude=/workspace --exclude=/.gadget ./ "$OUT/"
python3 - "$OUT" "${GALLERY:-}" "${REPO:-}" <<'PY'
import pathlib, re, sys
have = {"gallery": sys.argv[2], "page": sys.argv[3]}
for f in pathlib.Path(sys.argv[1]).rglob("*.md"):
    s = f.read_text(); t = re.sub(r"<!--no (gallery|page)-->(.*?)<!--/-->", lambda m: "" if have[m[1]] else m[2], s, flags=re.S)
    t = re.sub(r"<!--(gallery|page): (.*?)-->", lambda m: m[2] if have[m[1]] else "", t, flags=re.S)
    if re.search(r"<!--(no gallery|no page|gallery:|page:|/-->)", t): sys.exit(f"{f}: a marker for the gallery or the page is broken")
    if t != s: f.write_text(t)
PY
put() { { grep -rlIF "$1" "$OUT" --include='*.yml' --include='*.yaml' --include='*.md' || true; } | xargs -r sed -i "s|$1|$2|g"; }      # nothing to fill in: a published copy
left() { if grep -rnIF "$1" "$OUT" --include='*.yml' --include='*.yaml' --include='*.md'; then echo "the address $1 was not filled in" >&2; exit 1; fi; }
if [ -n "${REPO:-}" ]; then
  SLUG="${REPO#https://github.com/}"; SLUG="${SLUG%/}"; [[ "$SLUG" =~ ^[A-Za-z0-9-]+/[A-Za-z0-9._-]+$ ]] || { echo "REPO=https://github.com/you/project" >&2; exit 1; }
  put 'https://OWNER.github.io/REPO/' "https://${SLUG%%/*}.github.io/${SLUG#*/}/"; put 'OWNER/REPO' "$SLUG"; left 'OWNER'
fi
if [ -n "${GALLERY:-}" ]; then [[ "$GALLERY" =~ ^[a-z0-9.-]+$ ]] || { echo "GALLERY=screens.example.org (without https://)" >&2; exit 1; }; put 'https://GALLERY' "https://$GALLERY"; left 'https://GALLERY'
fi
python3 - "$OUT" <<'PY'
import gzip, hashlib, io, json, pathlib, re, sys, tarfile
root, bad = pathlib.Path(sys.argv[1]), []
SAY = [
    ("SDK token", r"mgst_[A-Za-z0-9_-]{20,}"), ("private key", r"-----BEGIN [A-Z ]*PRIVATE KEY"), ("API key", r"\b(sk-[A-Za-z0-9_-]{20,}|AKIA[0-9A-Z]{16}|AIza[0-9A-Za-z_-]{30,}|gh[pousr]_[A-Za-z0-9]{30,}|github_pat_[A-Za-z0-9_]{30,})"),
    ("home folder", r"/home/(?!user\b|runner\b)[a-z][a-z0-9_-]+|/Users/[A-Za-z]"), ("e-mail address", r"\b[A-Za-z0-9._%+-]+@(?!example\.|noreply\.)[A-Za-z0-9-]+\.(com|jp|net|org)\b"),
    ("Bluetooth or Wi-Fi address", r"(?i)\b(?:[0-9A-F]{2}:){5}[0-9A-F]{2}\b"), ("password in a setting", r"(?i)(password|passphrase|psk)\"?\s*[:=]\s*\"[^\"<]{8,}\""),
    ("place", r"(?<![\d.])(?:2[4-9]|3\d|4[0-6])\.\d{4,}\D{1,24}?1(?:2[2-9]|[34]\d|5[0-4])\.\d{4,}"),      # a pair that lies in or near Japan, whatever stands between the two
    ("place", r"(?i)\blat(?:itude)?\b[\"'\])]{0,4}\s*[:=,(]?\s*[\"']?-?\d{1,2}\.\d{4,}"),                     # anywhere else: with its name
    ("place", r"(?m)^[\d.]+,GADGET,gps,[0-9A-Fa-f]{16}"),                                                  # a receiver's reading in a raw recording
]
FINE_PLACES = re.compile(r"35\.6812|35\.1709|33\.8688")          # Tokyo and Nagoya station, the middle of Sydney: the only places that may stand here
FINE = {("e-mail address", "components/canvas/fonts/NOTICE-fonts.txt")}      # the authors in the font licences
text = {".vtt", ".md", ".txt", ".py", ".sh", ".js", ".mjs", ".c", ".h", ".inc", ".json", ".tsv", ".csv", ".yml", ".yaml", ".toml", ".sql", ".css", ".svg", ".webmanifest", ".html", ".hana", ".ble", ".core2", ".cores3", ".patch", ".lf", ".emulate", ".defaults", ".esp32", ".esp32s3", ""}
KNOWN = {".png", ".jpg", ".webp", ".woff2", ".gcda"}             # pictures, fonts, the profile of the JavaScript engine. Anything else that turns up stops the export until somebody has looked at it
# Only the two reviewed encodes may ship. No private recordings or raw captures.
TOURS = {
    "installer/setup.en.mp4": "5c262aa383fef7830585932e5893d6cd6b718cba92a17fcbc022053a25ba5672",
    "installer/setup.ja.mp4": "e1a638ff98c8cdb2e86d04457e6bb1523ee099f42c453ed4352e910c3ad2ccfa",
}
FONTS = "components/canvas/fonts/fonts.bin"                    # the only .bin that belongs here: a backup.bin of a gadget holds its token, its pairing and the last drives
plan = pathlib.Path("PLAN.md")                                  # words only this folder knows, one to a line of its block "private words": where somebody lives, names, folders. A published copy has neither
OWN = [w.strip() for b in re.findall(r"(?ms)^```private words\n(.*?)^```", plan.read_text()) for w in b.splitlines() if w.strip()] if plan.exists() else []
def look(r, t):
    for w in OWN:
        for m in re.finditer(re.escape(w), t, re.I): bad.append(f"{r}:{t.count(chr(10), 0, m.start()) + 1}: a private word of PLAN.md: {w}")
    if re.match(r"(# (?:hana|leaf)-raw |time,trip,t_s,)", t) and not r.startswith("test/fixtures/"): bad.append(f"{r}: a recording of a drive")
    for what, pattern in SAY:
        for m in re.finditer(pattern, t):
            if (what, r) not in FINE and not (what == "place" and FINE_PLACES.search(m[0])): bad.append(f"{r}:{t.count(chr(10), 0, m.start()) + 1}: {what}: {m[0][:24]}...")
    rows = [l.split(",") for l in t.splitlines() if l and l[0] != "#"] if ".csv" in r else []
    if rows and "lat" in rows[0]:                                 # a table of a drive with a satellite receiver
        i = rows[0].index("lat")
        if any(len(x) > i and re.fullmatch(r"-?\d{1,2}\.\d{4,}", x[i]) and not FINE_PLACES.search(x[i]) for x in rows[1:]): bad.append(f"{r}: place: its column lat is filled")
def demo_gif(b):
    """Only animation frames and a loop. Refuse comments, plain text, XMP and trailing data."""
    if not b.startswith(b"GIF89a") or len(b) < 13: return False
    table = lambda flags: 3 << ((flags & 7) + 1) if flags & 128 else 0
    i, frames = 13 + table(b[10]), 0
    loop = b"!\xff\x0bNETSCAPE2.0\x03\x01\x00\x00\x00"
    if not b.startswith(loop, i): return False
    i += len(loop)
    while i < len(b):
        if b[i] == 59: return frames > 1 and i + 1 == len(b)
        if b.startswith(b"!\xf9\x04", i) and b[i+7:i+8] == b"\x00":
            i += 8
        if b[i:i+1] != b"," or i + 11 >= len(b): return False
        i += 11 + table(b[i+9])
        while i < len(b) and b[i]: i += 1 + b[i]
        if i >= len(b): return False
        i += 1
        frames += 1
    return False

def webp(b):
    """the names of the parts of a WebP picture"""
    i = 12
    while i + 8 <= len(b): yield b[i:i + 4]; n = int.from_bytes(b[i + 4:i + 8], "little"); i += 8 + n + n % 2
def packed(r, d):
    """what is inside a .gz or .tar.gz, and in it again"""
    d = gzip.decompress(d)
    if not tarfile.is_tarfile(io.BytesIO(d)): return look(r, d.decode(errors="replace"))
    for m in tarfile.open(fileobj=io.BytesIO(d)):
        if m.uid or m.gid or m.uname or m.gname: bad.append(f"{r}: {m.name} belongs to {m.uname or m.uid}: pack it with --owner=0 --group=0 --numeric-owner")
        if m.isfile(): x = tarfile.open(fileobj=io.BytesIO(d)).extractfile(m.name).read(); packed(f"{r}/{m.name}", x) if m.name.endswith(".gz") else look(f"{r}/{m.name}", x.decode(errors="replace"))
for f in sorted(p for p in root.rglob("*") if p.is_symlink() or p.is_file()):
    r = str(f.relative_to(root))
    if f.is_symlink(): bad.append(f"{r}: a link"); continue
    bad += [f"{r}: its name has a private word of PLAN.md: {w}" for w in OWN if w.lower() in r.lower()]
    for what, pattern in SAY[:3]:                               # keys: in every file, whatever it is
        if f.suffix not in text and re.search(pattern.encode(), f.read_bytes()): bad.append(f"{r}: {what}")
    if f.name.startswith(".env"): bad.append(f"{r}: settings of this computer")
    if r == FONTS: continue
    elif r in TOURS:
        if hashlib.sha256(f.read_bytes()).hexdigest() != TOURS[r]: bad.append(f"{r}: video differs from the reviewed export")
    elif r in ("docs/demo.ja.gif", "docs/demo.en.gif"):
        if not demo_gif(f.read_bytes()): bad.append(f"{r}: invalid animation or extra metadata")
    elif f.suffix == ".gz": packed(r, f.read_bytes())
    elif f.suffix in (".jpg", ".png") and re.search(rb"Exif\0\0|eXIf|ns\.adobe\.com/xap|tEXt|zTXt|iTXt", f.read_bytes()) or f.suffix == ".webp" and {b"EXIF", b"XMP "} & set(webp(f.read_bytes())): bad.append(f"{r}: the camera's data are still in it (perhaps the place, too)")
    elif f.suffix not in text | KNOWN: bad.append(f"{r}: a kind of file nobody has looked at. If it may be published, add {f.suffix} to tools/export.sh")
    elif f.suffix in text and "third_party" not in r: look(r, f.read_text(errors="replace"))
# recorded answers of a car: nothing that reads like a serial or chassis number, and none of the requests the gadget refuses
PRIVATE = re.compile(r"21(81|83|84|90)|22F[1-3]..|22F802|09..")
def answers(o):
    if isinstance(o, dict):
        if "req" in o and "lines" in o: yield o["req"], "".join(l.split(" ", 1)[1].replace(" ", "") for l in o["lines"])
        for k, v in o.items():
            if isinstance(v, str) and re.fullmatch(r"[0-9A-F]{3}:2[12][0-9A-F]+", str(k)): yield k.split(":")[1], v
            else: yield from answers(v)
    elif isinstance(o, list):
        for x in o: yield from answers(x)
for f in (root / "test/fixtures").glob("*.json"):
    for req, h in answers(json.loads(f.read_text())):
        if PRIVATE.fullmatch(req): bad.append(f"{f.name}: {req} is private")
        for m in re.finditer(rb"[A-Z0-9]{9,}", bytes.fromhex(h)):
            if len(set(m[0])) > 3: bad.append(f"{f.name}: {req} contains something like a serial number")
print("\n".join(bad) if bad else f"nothing private found in {sum(1 for p in root.rglob('*') if p.is_file())} files, {sum(p.stat().st_size for p in root.rglob('*') if p.is_file()) / 1e6:.1f} MB")
sys.exit(bool(bad))
PY
[ -n "${GALLERY:-}" ] || ! grep -rqIF 'https://GALLERY' "$OUT/muse" || echo "The gallery has no address (GALLERY=screens.example.org): the texts say that it isn't open yet"
if grep -rlIF 'OWNER/REPO' "$OUT" --include='*.md' --include='*.yml' | grep -q .; then echo "not ready to be published: the texts still say OWNER/REPO. REPO=https://github.com/you/project" >&2; exit 1; fi
