#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""The drawing engine and the JavaScript around it, all of test/canvas/ in one go. Everything runs with address and undefined-behaviour checks:
  hostile      programs that mean harm (canvas/hostile.js): each ends as a mistake of the program or runs, none may harm the gadget
  reenter      arguments that change what the engine is just working on (canvas/reenter.js)
  starve       memory runs out at any place
  repaint      only what has changed is painted, and the picture is the same as painted anew (canvas/diff.sh)
  paint over   long drawing without clearing, on the list or straight into the screen's memory (canvas/base.sh; needs numpy)
  chrome       the same pictures as in Google Chrome (canvas/compare.py; only if google-chrome, numpy and Pillow are there)
Needs gcc and zlib, and two minutes. SIM_CHECKED: a folder in which the checked simulator may stay."""
import concurrent.futures as cf, json, os, pathlib, re, shutil, subprocess, sys, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
CANVAS = HERE.parent / "components/canvas"
FONTS = os.environ.get("HANASIM_FONTS") or str(CANVAS / "fonts/fonts.bin")
ENV = dict(os.environ, HANASIM_FONTS=FONTS, ASAN_OPTIONS="detect_leaks=1:allocator_may_return_null=1:max_allocation_size_mb=300", UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")


class Canvas(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory()
        cls.d = pathlib.Path(os.environ.get("SIM_CHECKED") or cls.tmp.name).resolve()
        cls.d.mkdir(parents=True, exist_ok=True)
        js = CANVAS / "third_party/quickjs"
        def engine(f):      # the engine, too: a pointer that went astray in the canvas may well be used in there
            if (cls.d / f"{f}.o").exists() and (cls.d / f"{f}.o").stat().st_mtime > (js / f"{f}.c").stat().st_mtime: return
            subprocess.run(["gcc", "-std=gnu11", "-O1", "-g", "-fsanitize=address", "-w", "-funsigned-char", "-fno-strict-aliasing", "-D_GNU_SOURCE", "-DNDEBUG", "-c", str(js / f"{f}.c"), "-o", str(cls.d / f"{f}.o")], check=True)
        with cf.ThreadPoolExecutor(4) as ex: list(ex.map(engine, ("quickjs", "libregexp", "libunicode", "dtoa")))
        r = subprocess.run([str(CANVAS / "sim/build.sh"), str(cls.d)], capture_output=True, text=True, env=dict(os.environ, SIM_FLAGS="-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer"))
        assert r.returncode == 0, r.stderr[-3000:]

    def play(self, *args):
        return subprocess.run([str(self.d / "hanasim"), *args], capture_output=True, text=True, errors="replace", timeout=300, env=ENV)

    def script(self, *cmd):
        r = subprocess.run([str(c) for c in cmd], capture_output=True, text=True, errors="replace", timeout=1200, cwd=HERE / "canvas", env=dict(ENV, OUT=str(self.d), HANASIM=str(self.d / "hanasim")))
        self.assertEqual(r.returncode, 0, (r.stdout + r.stderr)[-4000:])

    def test_hostile(self):
        self.script(sys.executable, "hostile.py", self.d / "hanasim")

    def reenter(self, a, b):
        """None if jobs a to b of reenter.js did no harm"""
        r = self.play("--scene", "driving", "--seconds", "60", "--with", json.dumps({"shared": {"from": a, "to": b}}), str(HERE / "canvas/reenter.js"))
        return None if r.returncode == 0 and not r.stderr and f"done = {b - a}" in r.stdout else r

    def test_reenter(self):
        jobs = int(re.search(r"jobs (\d+)", self.play("--scene", "driving", "--seconds", "0.1", str(HERE / "canvas/reenter.js")).stdout)[1])
        self.assertGreater(jobs, 4000)
        bad = []
        with cf.ThreadPoolExecutor(os.cpu_count()) as ex:
            parts = [(a, min(a + 100, jobs)) for a in range(0, jobs, 100)]
            for (a, b), r in zip(parts, ex.map(lambda p: self.reenter(*p), parts)):
                if r: bad += [(k, one) for k, one in zip(range(a, b), ex.map(lambda k: self.reenter(k, k + 1), range(a, b))) if one] or [(a, r)]      # which of the hundred was it?
        def tell(k, r):
            where = " < ".join(re.findall(r"#\d+ \S+ in (\w+ \S*(?:canvas|hana)\S*)", r.stderr)[:4])
            what = (re.findall(r"AddressSanitizer: (\S+)|runtime error: (.*)", r.stderr) or [(r.stdout[-300:] + r.stderr[-300:], "")])[0]
            name = re.findall(r"now ([^\"]*)", self.play("--scene", "none", "--seconds", "0.1", "--with", json.dumps({"shared": {"from": k, "to": k + 1}}), str(HERE / "canvas/reenter.js")).stdout.split('"console"')[-1])
            return f"{k} {name[0] if name else ''}: {what[0] or what[1]} {where}"
        self.assertEqual(len(bad), 0, "\n" + "\n".join(tell(k, r) for k, r in bad[:60]))

    def test_starve(self):
        self.script(sys.executable, "starve.py", self.d / "starve", 200)

    def test_repaint(self):
        self.script("./diff.sh", 24, 80)

    def test_paint_over(self):
        try: import numpy
        except ImportError: self.skipTest("numpy is missing")
        self.script("./base.sh", 16, 60)

    def test_chrome(self):
        try: import numpy, PIL
        except ImportError: self.skipTest("numpy or Pillow is missing")
        if not shutil.which("google-chrome"): self.skipTest("no google-chrome")
        self.script(sys.executable, "compare.py", self.d / "chrome")


if __name__ == "__main__":
    unittest.main()
