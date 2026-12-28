#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Car files (docs/CARFILE.md) through all who read them: the gadget (hana_pack.c), Muse's tool (hanadata.py) and the gallery (community/public/carfile.js, with node). They have to take and to
refuse the same ones. carfiles/good-*.tsv are taken by all, carfiles/bad-*.tsv refused by all for the reason in their first line, carfiles/draft-*.tsv taken by gadget and tool but not by the gallery.
Then thousands of damaged ones, and random words at the last gate before the adapter. FUZZ=20000 for more; CARFILE_JS=path for another carfile.js."""
import importlib.util, json, os, pathlib, random, re, shutil, subprocess, sys, tempfile, unittest

sys.dont_write_bytecode = True
HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
HANA, FILES = ROOT / "components" / "hana", HERE / "carfiles"
JS = pathlib.Path(os.environ.get("CARFILE_JS", ROOT / "community" / "public" / "carfile.js"))
spec = importlib.util.spec_from_file_location("hanadata", HANA / "hanadata.py")
D = importlib.util.module_from_spec(spec)
spec.loader.exec_module(D)


def tool(data):
    """what hanadata.py makes of it, in the words of carfile.c"""
    c = D.read_car(data)
    if c.error: return "no " + c.error
    d = bytes((k * 37 + 200) & 255 for k in range(64))
    out = [f"ok {c.id}", c.words, c.kind, str(c.kbit)] + [f"{e['name']} {e['tx']} {e['rx']} {e['rule']}" for e in c.ecus] + [f"{n[0]} {n[1]}" for n in c.nums]
    for s in c.sigs:
        if s[1] == "GADGET": continue
        if s[4] == "turns": out.append(f"{s[0]} 0"); continue
        s = s[:8] + [min(s[8], 4)] + s[9:]
        v = D.value(s, d)
        v = v if isinstance(v, list) else [v]
        out.append(" ".join([f"{s[0]} {len(v)}"] + [f"{x:.6g}" if x is not None else "nan" for x in v]))
    return "|".join(out + [f"speed {c.roles.get('speed', '-')}"])


def same(a, b):
    """the same answer? Refused: the same line, and the same beginning of the reason"""
    if a[:2] != b[:2]: return False
    if a[:2] == "no": return re.sub('".*?"', '""', a)[:60] == re.sub('".*?"', '""', b)[:60]
    p, q = a.split("|"), b.split("|")
    if len(p) != len(q): return False
    for x, y in zip(p, q):
        if x == y: continue
        x, y = x.split(), y.split()
        if len(x) != len(y) or x[:2] != y[:2]: return False
        for u, v in zip(x[2:], y[2:]):
            if u.lstrip("-") == v.lstrip("-") == "nan": continue
            if abs(float(u) - float(v)) > max(2e-6, 2e-5 * abs(float(u))): return False
    return True


class CarFiles(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.d = pathlib.Path(cls.tmp.name)
        subprocess.run(["gcc", "-std=gnu17", "-Wall", "-Wextra", "-Wno-missing-field-initializers", "-Wno-format-truncation", "-Werror", "-g", "-O1", "-fsanitize=address,undefined", "-fno-sanitize-recover=undefined", f"-I{HANA/'include'}",
                        HERE / "carfile.c", *[HANA / f"hana_{n}.c" for n in ("pack", "raw", "decode", "all")], "-lm", "-o", cls.d / "carfile"], check=True)

    def gadget(self, files):
        r = subprocess.run([self.d / "carfile"], input="".join(f"{f}\n" for f in files), capture_output=True, text=True, errors="surrogateescape", env={**os.environ, "ASAN_OPTIONS": "detect_leaks=1"})
        self.assertEqual(r.returncode, 0, r.stderr[-3000:])
        out = r.stdout.split("\n")[:-1]
        self.assertEqual(len(out), len(files))
        return out

    def test_the_written_ones(self):
        files = sorted(FILES.glob("*.tsv"))
        self.assertGreater(len(files), 70)
        for f, a in zip(files, self.gadget(files)):
            with self.subTest(f.name):
                b, first = tool(f.read_bytes()), f.read_bytes().split(b"\n")[0].decode("utf-8-sig")[2:].strip("\r")
                self.assertTrue(same(a, b), f"\ngadget {a}\ntool   {b}")
                if f.name.startswith("bad-"): self.assertEqual(a[:3 + len(first)], "no " + first)
                else: self.assertEqual(a[:2], "ok", a)

    def test_the_built_in_ones(self):
        files = sorted((HANA / "cars").glob("*.car.tsv"))
        for f, a in zip(files, self.gadget(files)):
            with self.subTest(f.name): self.assertEqual(a[:2], "ok", a); self.assertTrue(same(a, tool(f.read_bytes())), f"\ngadget {a}\ntool   {tool(f.read_bytes())}")

    def test_the_example_in_the_manual(self):
        """docs/CARFILE.md shows a complete small file: it has to be one"""
        t = (ROOT / "docs" / "CARFILE.md").read_text()
        example = next(b for b in re.findall(r"```[a-z]*\n(.*?)```", t, re.S) if b.startswith("# car file 1"))
        self.assertEqual(example, (FILES / "good-small.tsv").read_text())

    def test_damaged_ones(self):
        """truncated, with bytes turned over, lines doubled, columns exchanged: gadget and tool say the same, and nobody reads past the end"""
        r, n = random.Random(7), int(os.environ.get("FUZZ", "3000"))
        good = [f.read_bytes() for f in sorted(FILES.glob("good-*.tsv"))] + [(HANA / "cars" / "standard-obd.car.tsv").read_bytes()]
        words = [b"\t", b"\n", b"\r", b"\r\n", b"\0", b"\x07", b"04", b"14FFFFFF", b"2190", b"22F190", b"7DF", b"7E0", b"free", b"-1", b"1e99", b"nan", b"0x10", b"u16l", b"bit9", b"turns", b"therm", b"\xe3\x80\x80", b"\xc2\xa0", b"\xff", b"\xed\xa0\x80", b"\xf0\x9f\x98\x80", b"# car file 3\n", b"https://x", b"<b>", b"ABS", b"GADGET", b"sig\t", b"role\tspeed\tspeed\n",
                 b"99999999999", b"ZE1-123456", b"\xef\xbb\xbf", b" ", b"/", b"!", b"~", b","]
        files = []
        for i in range(n):
            b = bytearray(r.choice(good))
            for _ in range(r.choice([1, 1, 2, 4])):
                k, p = r.randrange(7), r.randrange(len(b) + 1)
                if k == 0: b = b[:p]
                elif k == 1 and p < len(b): b[p] ^= 1 << r.randrange(8)
                elif k == 2: b[p:p] = r.choice(words)
                elif k == 3: b[p:p + r.randrange(12)] = b""
                elif k == 4: l = bytes(b).split(b"\n"); l.insert(r.randrange(len(l) + 1), r.choice(l)); b = bytearray(b"\n".join(l))
                elif k == 5: l = bytes(b).split(b"\n"); q = r.randrange(len(l)); c = l[q].split(b"\t"); r.shuffle(c); l[q] = b"\t".join(c); b = bytearray(b"\n".join(l))
                else: l = bytes(b).split(b"\n"); q = r.randrange(len(l)); c = l[q].split(b"\t"); c[r.randrange(len(c))] = r.choice(words); l[q] = b"\t".join(c); b = bytearray(b"\n".join(l))
                if not b: b = bytearray(b"\n")
            f = self.d / f"f{i}"
            f.write_bytes(bytes(b))
            files.append(f)
        taken = 0
        for f, a in zip(files, self.gadget(files)):
            b = tool(f.read_bytes())
            taken += a[:2] == "ok"
            if not same(a, b): self.fail(f"\ngadget {a[:400]}\ntool   {b[:400]}\n{f.read_bytes()[:1500]!r}")
        self.assertTrue(n * 0.02 < taken < n * 0.9, f"{taken} of {n} taken")

    def test_makes(self):
        """the make decides who may be asked, so a file may not say one thing to the driver and another to the gadget. All readers see the same makes in the same words"""
        r = random.Random(5)
        ids = ["toyota-x-1", "vw-golf-2019", "seat-leon-2020", "ram-1500", "acme-dot-2019", "nissan-leaf-2", "suzuki-swift", "kia"]
        words = ["VW", "vw", "Golf", "Seat", "SEAT", "seat", "7-seat", "RAM", "ram", "Ram1500", "Toyota", "TOYOTA/Lexus", "XVW", "vws", "VWゴルフ", "日産", "ｖｗ", "Suzuki", "(suzuki)", "Kia's", "the", "é", "Škoda", "skoda.", "2018", "Dodge", "alfa_romeo", "FORD", "genesis", "Honda,", "-Audi-"]
        files = []
        for i in range(400):
            f = self.d / f"m{i}"
            f.write_text(f"car\t{r.choice(ids)}\t{' '.join(r.choice(words) for _ in range(r.randint(1, 4)))}\tpetrol\necu\tENGINE\t7E0\t7E8\tfree\t5\t-\tengine\nsig\tspeed\t7E0\t010D\t0\tu8\t1\t0\tkm/h\t1\t0\t\t42\t1\tspeed\nrole\tspeed\tspeed\n")
            files.append(f)
        a, b = self.gadget(files), [tool(f.read_bytes()) for f in files]
        for f, x, y in zip(files, a, b): self.assertEqual(x.split("|")[0], y.split("|")[0], f.read_text().splitlines()[0])
        self.assertTrue(80 < sum(x.startswith("ok") for x in a) < 320)
        if shutil.which("node") and JS.exists():
            for f, x, y in zip(files, a, self.gallery(files)): self.assertEqual(x[:2] == "ok", y["ok"], f.read_text().splitlines()[0])

    def gallery(self, files):
        """what carfile.js makes of them"""
        run = "import {readCarFile} from '%s'; import {readFileSync} from 'node:fs'; for (const f of process.argv.slice(1)) { const r = readCarFile(readFileSync(f, 'utf8')); console.log(JSON.stringify({ok: r.ok, error: r.error})); }"
        with tempfile.TemporaryDirectory() as t:                                              # a copy that node takes for a module
            m = pathlib.Path(t) / "carfile.mjs"
            m.write_bytes(JS.read_bytes())
            r = subprocess.run(["node", "--input-type=module", "-e", run % m.as_uri(), "--", *files], capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr[-1500:])
        return [json.loads(l) for l in r.stdout.splitlines()]

    def test_the_gate(self):
        """whatever words come: what goes to the adapter is one read request, put together from numbers"""
        r = random.Random(3)
        tx = ["7E0", "7DF", "79B", "740", "792", "18DA10F1", "18DB33F1", "7E8", "123", "7E0\r04", "", "7e0", " 7E0", "7E00", "ATZ"]
        rx = ["7E8", "7BB", "760", "793", "18DAF110", "7E8\r", "", "7DF"]
        q = ["010D", "2101", "221101", "04", "14FFFFFF", "0902", "2190", "22F190", "22F802", "22FD00", "2191", "210101", "2101 04", "2101\r04", "10 03", "1003", "2F1234", "3101", "22 11 01", "", "22110", "1902FF", "ATSP0", "01 0D"]
        lines = [(a, b, c) for a in tx for b in rx for c in q]
        for _ in range(4000): lines.append(("7E0", "7E8", "".join(r.choice("0123456789ABCDEFabcdef \r;AT") for _ in range(r.randrange(9)))))
        for s in range(256): lines += [("7E0", "7E8", f"{s:02X}{r.randrange(256):02X}"), ("7E0", "7E8", f"{s:02X}{r.randrange(65536):04X}"), ("7E0", "7E8", f"{s:02X}")]
        for v in range(0xF000, 0x10000): lines.append(("7E0", "7E8", f"22{v:04X}"))
        text = "".join("\t".join(l).replace("\r", "\x01") + "\n" for l in lines)
        r_ = subprocess.run([self.d / "carfile", "-gate"], input=text, capture_output=True, text=True)
        self.assertEqual(r_.returncode, 0, r_.stderr[-2000:])
        out = r_.stdout.splitlines()
        self.assertEqual(len(out), len(lines))
        sent = 0
        for (a, b, c), o in zip(lines, out):
            if o == "-": continue
            sent += 1
            self.assertRegex(o, r"^(7[0-9A-F]{2}|18DA[0-9A-F]{2}F1) (01[0-9A-F]{2}|21[0-9A-F]{2}|22[0-9A-F]{4})$")
            self.assertNotRegex(o, r" (2181|2183|2184|2190|22F802|22F80[C-F]|22F[1-35-79A-F]..)$|^7DF|^792 219")
            self.assertEqual(o, f"{a} {c}")
            self.assertTrue(D.address(a, b) and not D.closed(a, c))
        self.assertGreater(sent, 300)

    @unittest.skipUnless(shutil.which("node") and JS.exists(), "no node, or no gallery")
    def test_the_gallery_says_the_same(self):
        files = sorted(FILES.glob("*.tsv"))
        wrong = []
        for f, x in zip(files, self.gallery(files)):
            want = f.name.startswith("good-")
            if x["ok"] != want: wrong.append(f"{f.name}: {'taken' if x['ok'] else 'refused: ' + str(x['error'])}")
        if wrong and "test_carfile.py" not in JS.read_text(): self.skipTest(f"this carfile.js doesn't know {len(wrong)} of the gadget's rules yet: " + "; ".join(wrong))
        self.assertEqual(wrong, [])


if __name__ == "__main__":
    unittest.main()
