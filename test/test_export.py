#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""What tools/export.sh lets through and what it doesn't: it is the last look before the sources are published. And what a release says (.github/workflows/release.yml)"""
import collections, gzip, io, os, pathlib, re, shutil, subprocess, tarfile, tempfile, unicodedata, unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent
PLACES = "OWNER/REPO" in (ROOT / "setup.md").read_text()        # False: this is a published copy, its addresses have been filled in already


@unittest.skipUnless(shutil.which("rsync"), "no rsync")
class Export(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.tree = pathlib.Path(cls.tmp.name) / "tree"
        shutil.copytree(ROOT, cls.tree, ignore=shutil.ignore_patterns("managed_components", ".git", "node_modules", ".wrangler", ".data", "__pycache__", "build*"))
        cls.n = 0

    @classmethod
    def tearDownClass(cls): cls.tmp.cleanup()

    def export(self, **env):
        type(self).n += 1
        out = pathlib.Path(self.tmp.name) / f"out{self.n}"
        r = subprocess.run([self.tree / "tools/export.sh", out], capture_output=True, text=True, env={"PATH": "/usr/bin:/bin:/usr/local/bin", **env})
        return r.returncode, r.stdout + r.stderr, out

    @unittest.skipUnless(PLACES, "a published copy")
    def test_as_it_is(self):
        code, said, out = self.export(REPO="https://github.com/example/hanasumeter", GALLERY="screens.example.org")
        self.assertEqual(code, 0, said); self.assertIn("nothing private found", said)
        for name in ("PLAN.md", "tools/release_day.sh", "managed_components"): self.assertFalse((out / name).exists(), name)
        texts = {str(f.relative_to(out)): f.read_text() for f in out.rglob("*.md")}
        for name, t in texts.items():
            if name == "CONTRIBUTING.md": continue            # it explains how this works
            for word in ("OWNER/REPO", "https://GALLERY", "isn't open yet", "not open yet", "isn't online yet", "まだ公開して", "<!--no ", "<!--/-->"): self.assertNotIn(word, t, name)
        for name in ("README.md", "setup.md", "setup.ja.md", "components/hana/NEWCAR.md", "muse/skills/car-gadget-screens/SKILL.md"): self.assertIn("https://screens.example.org", texts[name], name)
        for name in ("README.md", "README.en.md", "setup.md", "setup.ja.md"): self.assertIn("https://example.github.io/hanasumeter/", texts[name], name)

    @unittest.skipUnless(PLACES, "a published copy")
    def test_before_the_gallery_is_open(self):
        """a person must not be sent to an address that doesn't exist, and nothing is published with the placeholder for the repository in it"""
        code, said, out = self.export(REPO="https://github.com/example/hanasumeter")
        self.assertEqual(code, 0, said); self.assertIn("the texts say that it isn't open yet", said)
        for name, words in (("README.en.md", "It isn't open yet"), ("README.md", "まだ公開していない"), ("setup.md", "isn't open yet"), ("setup.ja.md", "まだ公開していません"), ("CHANGELOG.md", "not open yet"), ("components/hana/NEWCAR.md", "leave out step 8"),
                            ("muse/skills/car-gadget-screens/SKILL.md", "isn't open yet"), ("muse/skills/car-gadget-newcar/SKILL.ja.md", "まだ公開していません")):
            t = (out / name).read_text()
            self.assertIn(words, t, name); self.assertNotIn("<!--", t.replace("<!--gc", ""), name)
        for name in ("README.md", "README.en.md", "setup.md", "setup.ja.md", "CHANGELOG.md"): self.assertNotIn("https://GALLERY", (out / name).read_text(), name)
        code, said, _ = self.export()
        self.assertEqual(code, 1, said); self.assertIn("OWNER/REPO", said)

    def test_a_version_of_somebodys_own(self):
        """after tools/mine.sh nothing sends people, or their Muse, back to the repository it was forked from; also not what a merge from there brings later"""
        code, said, out = self.export(REPO="https://github.com/example/hanasumeter")
        self.assertEqual(code, 0, said)
        was = re.search(r"raw\.githubusercontent\.com/([\w-]+/[\w.-]+)/main/setup\.md", (out / "README.en.md").read_text())[1]      # in a published copy the address has been filled in long ago
        original = re.search(r"\| the original \|.*\(https://github\.com/([\w-]+/[\w.-]+)\)", (out / "docs/VERSIONS.md").read_text())[1]      # another one than in the README, when this already is somebody's own version
        page = lambda r: "https://{}.github.io/{}/".format(*r.split("/"))
        mine = lambda: subprocess.run([out / "tools/mine.sh", "anna/my.car"], check=True, capture_output=True, text=True).stdout
        self.assertIn("https://github.com/anna/my.car/settings", mine())
        with open(out / "docs/BOARDS.md", "a") as f: f.write(f"\nNew in the original: https://github.com/{original}/issues, {page(original)} and https://github.com/{original}er\n")
        mine(); mine()
        for f in [*out.rglob("*.md"), *out.rglob("*.yml")]:
            for r in {was, original} if f.name != "VERSIONS.md" else (): self.assertNotRegex(f.read_text(), re.escape(r) + r"\b|" + re.escape(page(r)), str(f))
        self.assertIn(f"https://github.com/{original}", (out / "docs/VERSIONS.md").read_text())
        for name in ("README.md", "setup.ja.md"): self.assertIn("https://anna.github.io/my.car/", (out / name).read_text(), name)
        self.assertIn(f"https://github.com/anna/my.car/issues, https://anna.github.io/my.car/ and https://github.com/{original}er", (out / "docs/BOARDS.md").read_text())
        self.assertIn("https://raw.githubusercontent.com/anna/my.car/main/setup.md", (out / "README.en.md").read_text())
        self.assertNotEqual(subprocess.run([out / "tools/mine.sh", "https://github.com/anna/my.car"], capture_output=True).returncode, 0)

    def test_language_and_preview(self):
        ja, en = [(ROOT / f).read_text() for f in ("README.md", "README.en.md")]
        self.assertIn("[English](README.en.md)", ja[:200])
        self.assertIn("[日本語](README.md)", en[:200])
        for text, setup, demo, scope in ((ja, "setup.ja.md", "demo.ja", "試用版"), (en, "setup.md", "demo.en", "preview")):
            self.assertIn(f"/main/{setup}", text)
            lead = text.split("![", 1)[0]
            for word in ("Muse", "自分好み" if demo == "demo.ja" else "dashboard"):
                self.assertIn(word, lead)
            chart = "docs/fast-charge." + demo.split(".")[-1] + ".svg"
            intro = text.split("## ")[0]
            self.assertIn("ZE1", intro)
            self.assertIn("M5Stack", intro)
            self.assertIn("OBD-II", intro)
            self.assertIn("スマホ" if demo == "demo.ja" else "phone", intro)
            self.assertEqual(re.search(r"!\[.*?\]\((.*?)\)", intro)[1], f"docs/{demo}.gif")
            self.assertNotIn(chart, intro)
            for kw in (47.1, 46.8, 31.6):
                self.assertIn(f">{kw}</text>", (ROOT / chart).read_text())
            self.assertIn(chart, text)
            self.assertEqual(text.count(f"docs/{demo}.gif"), 1)
            self.assertEqual(text.count("```js\n"), 1)
            gif = (ROOT / f"docs/{demo}.gif").read_bytes()
            self.assertTrue(gif.startswith(b"GIF89a"))
            self.assertIn(b"NETSCAPE2.0", gif)
            self.assertLess(len(gif), 4_000_000)
            self.assertIn(f"docs/{demo}.png", text)
            self.assertTrue(intro.rstrip().endswith("(#始め方)" if demo == "demo.ja" else "(#getting-started)"))
            tested = next(section for section in text.split("## ") if chart in section)
            for word in ("0.6.4", "0.6.3", "0.6.2", "0.6.1", "0.6.0", scope, "0.5.0"):
                self.assertIn(word, tested)
            prices = re.findall(r"^\| \[.*?\]\(https://.*?\).*?\| ¥([0-9,]+) \|$", text, re.M)
            self.assertEqual(len(prices), 4)
            total = sum(int(p.replace(",", "")) for p in prices)
            self.assertNotIn(f"{total:,}", intro)
            self.assertIn("553 km", text)
            self.assertIn("563 km", text)
        self.assertEqual(ja.split("```js\n")[1].split("```")[0], en.split("```js\n")[1].split("```")[0])

    def test_links_lead_somewhere(self):
        """every link inside the project names a file that is published, and a heading that stands in it"""
        def slug(h):
            h = re.sub(r"<[^>]+>", "", re.sub(r"!?\[([^\]]*)\]\([^)]*\)", r"\1", h)).strip().lower().replace(" ", "-")
            return "".join(c for c in h if c in "-_" or unicodedata.category(c)[0] in "LN" or unicodedata.category(c) in ("Mn", "Mc", "Pc"))
        def heads(f):
            n, all, code = collections.Counter(), set(), False
            for l in f.read_text().splitlines():
                if l.startswith("```"): code = not code
                m = None if code else re.match(r"#{1,6}\s+(.*?)\s*#*$", l)
                if m: s = slug(m[1]); all.add(f"{s}-{n[s]}" if n[s] else s); n[s] += 1
            return all
        code, said, out = self.export(REPO="https://github.com/example/hanasumeter")
        self.assertEqual(code, 0, said); seen = 0
        for f in out.rglob("*.md"):
            for m in re.finditer(r"\]\(\s*<?([^)\s>]+)", f.read_text()):
                if re.match(r"[a-z]+:|/", m[1]): continue
                path, _, head = m[1].partition("#"); to = (f.parent / path).resolve() if path else f; seen += 1
                with self.subTest(f"{f.relative_to(out)}: {m[1]}"):
                    self.assertTrue(to.exists(), "no such file")
                    if head and to.suffix == ".md": self.assertIn(head.lower(), heads(to), "no such heading")
        self.assertGreater(seen, 100)

    def test_words_that_stay_at_home(self):
        """PLAN.md stays at home, and with it a list of words: where somebody lives, a name, a folder. None of them gets out, neither in a text nor in the name of a file"""
        plan, town, was = self.tree / "PLAN.md", "Enten" + "hausen", (self.tree / "PLAN.md").read_bytes() if (self.tree / "PLAN.md").exists() else None
        a, b = self.tree / "docs/drive.md", self.tree / f"docs/to-{town.lower()}.md"
        try:
            plan.write_text(f"# Plan\n\n```private words\n{town}\nZur Blumen" "strasse 13\n```\n")
            a.write_text(f"From here\nto {town.lower()} in an hour"); b.write_text("nothing")
            code, said, out = self.export(REPO="https://github.com/example/hanasumeter")
            self.assertEqual(code, 1, said); self.assertIn(f"docs/drive.md:2: a private word of PLAN.md: {town}", said); self.assertIn(f"{b.name}: its name", said); self.assertFalse((out / "PLAN.md").exists())
            a.unlink(); b.unlink(); code, said, _ = self.export(REPO="https://github.com/example/hanasumeter"); self.assertEqual(code, 0, said)
        finally:
            for f in (a, b, plan): f.unlink(missing_ok=True)
            if was is not None: plan.write_bytes(was)

    def test_what_a_release_says(self):
        """the last step of release.yml, word for word: the change log of this version, where to install it from, and links that lead somewhere from there"""
        flow = (ROOT / ".github/workflows/release.yml").read_text(); script = re.sub(r"(?m)^ {10}", "", flow[flow.index("run: |\n", flow.index("  release:\n")) + 7:])
        version = re.search(r'#define HANA_VERSION "(.*)"', (ROOT / "components/hana/include/hana.h").read_text())[1]
        with tempfile.TemporaryDirectory() as d:
            d = pathlib.Path(d); (d / "bin").mkdir(); (d / "elf").mkdir(); (d / "elf/core2.elf.gz").write_bytes(b"x"); shutil.copy(ROOT / "CHANGELOG.md", d)
            (d / "bin/gh").write_text('#!/bin/sh\necho "$@" > said.txt\n'); (d / "bin/gh").chmod(0o755)
            env = {"PATH": f"{d}/bin:{os.environ['PATH']}", "GITHUB_REF_NAME": "v" + version, "GITHUB_REPOSITORY": "example/hanasumeter", "PAGE": "https://example.github.io/hanasumeter/"}
            r = subprocess.run(["bash", "--noprofile", "--norc", "-eo", "pipefail", "-c", script], cwd=d, env=env, capture_output=True, text=True); self.assertEqual(r.returncode, 0, r.stderr)
            notes, said = (d / "notes.md").read_text(), (d / "said.txt").read_text()
            self.assertIn(f"release create v{version} --draft", said); self.assertIn("elf/core2.elf.gz", said)
            if version in ("0.6.0", "0.6.1", "0.6.2", "0.6.3", "0.6.4"):
                self.assertIn("--prerelease", said)
                self.assertIn("試用版", notes); self.assertIn("preview", notes)
            self.assertIn("https://example.github.io/hanasumeter/", notes); self.assertGreater(len(notes), 300); self.assertNotIn("\n## ", notes)
            for m in re.finditer(r"\]\(([^)]+)\)", notes): self.assertRegex(m[1], r"^https?://")
            env["GITHUB_REF_NAME"] = "v9.9.9"; self.assertNotEqual(subprocess.run(["bash", "--noprofile", "--norc", "-eo", "pipefail", "-c", script], cwd=d, env=env, capture_output=True).returncode, 0, "a version the change log doesn't know")

    @unittest.skipUnless((ROOT / "tools/release_day.sh").exists(), "a published copy")
    def test_the_day_of_the_release_only_looks(self):
        """without --really nothing is written, neither here nor on GitHub, and what isn't known stops it"""
        with tempfile.TemporaryDirectory() as d:
            d = pathlib.Path(d); (d / "gh").write_text(f'#!/bin/sh\necho "$@" >> {d}/calls.txt\nexit 1\n'); (d / "gh").chmod(0o755)
            env = {**os.environ, "GH": str(d / "gh"), "WORK": str(d / "work"), "DAY": str(d / "day"), "REMOTE": str(d / "nothing.git"), "RAW": "http://127.0.0.1:9", "WEB": "http://127.0.0.1:9", "PAGE": "http://127.0.0.1:9"}
            for words in ([], ["prepare"], ["publish"]):
                r = subprocess.run([ROOT / "tools/release_day.sh", *words], env=env, capture_output=True, text=True, stdin=subprocess.DEVNULL); self.assertEqual(r.returncode, 0, r.stdout + r.stderr); self.assertIn("これから", r.stdout)
            self.assertEqual(sorted(f.name for f in d.iterdir()), ["calls.txt", "gh"])
            for l in (d / "calls.txt").read_text().splitlines(): self.assertNotRegex(l, r"-X|--input| -[fF] ")
            for words in (["publish", "--really"], ["prepare", "--realy"], ["publsh", "--really"]): self.assertNotEqual(subprocess.run([ROOT / "tools/release_day.sh", *words], env=env, capture_output=True, stdin=subprocess.DEVNULL).returncode, 0, words)

    def test_own_recordings_stay_at_home(self):
        """what tools/gadget.py leaves in the folder is neither copied nor looked at"""
        f = self.tree / "workspace/hana-log/data/drive.csv"
        f.parent.mkdir(parents=True); f.write_text("time,lat,lon\n10:00,48.137154,11.576124\n")
        try: code, said, out = self.export(REPO="https://github.com/example/hanasumeter")
        finally: shutil.rmtree(self.tree / "workspace")
        self.assertEqual(code, 0, said); self.assertFalse((out / "workspace").exists())

    def test_no_gif_comments_in_the_readme(self):
        f = self.tree / "docs/demo.ja.gif"
        original = f.read_bytes()
        try:
            f.write_bytes(original[:-1] + b"!\xfe\x03abc\x00;")
            code, said, _ = self.export(REPO="https://github.com/example/hanasumeter")
            self.assertEqual(code, 1, said)
            self.assertIn("extra metadata", said)
        finally:
            f.write_bytes(original)

    def test_what_must_not_get_out(self):
        def tar(user, name="notes.txt", text=b"x"):
            b = io.BytesIO()
            with tarfile.open(fileobj=b, mode="w:gz") as t:
                m = tarfile.TarInfo(name); m.size = len(text); m.uname = user
                t.addfile(m, io.BytesIO(text))
            return b.getvalue()
        token = b"mgst_" + b"A" * 24
        for name, data, why in (("notes.jsonc", b"{}", "kind of file"), ("private/diary.log", b"x", "kind of file"), ("a.md", b"write to " + b"somebody@" + b"gmail.com", "e-mail"),
                                ("a.txt", b"35.6" + b"581,139.7017", "place"), ("north.txt", b"40.5" + b"12345 / 141.488345", "place"), ("abroad.json", b'{"lat"' + b': 48.137154, "lon": 11.576124}', "place"),
                                ("drive.csv", b"time,lat,lon\n10:00,48.137154,11.576124\n", "place"), ("raw.csv.gz", gzip.compress(b"s,ecu,request,hex\n1.0,GADGET,gps,1cb1a2030b3f4c5d\n"), "place"), ("a.csv.gz", gzip.compress(token), "SDK token"), ("a.tar.gz", tar("somebody"), "belongs to somebody"),
                                ("b.tar.gz", tar("", "x.csv.gz", gzip.compress(b"key " + token)), "SDK token"), ("a.jpg", b"\xff\xd8\xff\xe1\0\x10Exif\0\0MM", "camera"), ("b.txt", b"see /home/" + b"somebody/x", "home folder"),
                                ("backup.bin", b"\xff" * 99 + token, "SDK token"), ("docs/flash.bin", b"\xff" * 99, "kind of file"), ("log.txt", b"adapter a4:c1:38:" + b"5b:0e:77", "Bluetooth"), (".env.local", b"X=1", "settings"),
                                ("photo.png", b"\x89PNG....tEXt" + b"Author", "camera"), ("film.webp", b"RIFF\x20\0\0\0WEBPVP8 \3\0\0\0abc\0EXIF\4\0\0\0II*\0", "camera"), ("drive.txt", b"# leaf-" + b"raw 1, start 2026", "recording")):
            with self.subTest(name):
                f = self.tree / name
                f.parent.mkdir(exist_ok=True); f.write_bytes(data)
                try: code, said, _ = self.export(REPO="https://github.com/example/hanasumeter")
                finally: f.unlink()
                self.assertEqual(code, 1, said); self.assertIn(why, said); self.assertIn(name, said)


if __name__ == "__main__":
    unittest.main()
