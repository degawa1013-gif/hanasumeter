#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Programs on the gadget, with the real sources on a PC.
  Prog    the manager of the programs (hana_prog.c) alone, with real threads: new versions, a screen that stops, sample values, recording and turning pages while something is being sent, the time after a
          crash, the order of the pages, requests that make no sense (prog/harness.c). TSAN=1 also looks for tasks that get in each other's way.
  Whole   the whole gadget in the simulated car of test/car, as the driver has it before them: what is on the screen, who may touch what, whether an alert is really seen, how old a value may get
          (prog/whole.c; every task a fiber, so each run is the same)
Needs what components/canvas/sim/build.sh makes (SIM_DIR), the font pack (HANASIM_FONTS) and cJSON (in managed_components after the firmware has been built once)."""
import gzip, os, pathlib, shutil, subprocess, sys, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
ROOT = HERE.parent
CANVAS, HANA = ROOT / "components/canvas", ROOT / "components/hana"
SIM = pathlib.Path(os.environ.get("SIM_DIR", str(pathlib.Path.home() / ".cache/hanasumeter/sim")))
FONTS = os.environ.get("HANASIM_FONTS", str(CANVAS / "fonts/fonts.bin"))
JSON = ROOT / "managed_components/espressif__cjson/cJSON"
ENGINE = [CANVAS / f"{n}.c" for n in "canvas2d canvas_paint canvas_font canvas_color canvas_png canvas_js canvas_pool canvas_sci canvas_shared canvas_image canvas_trial".split()]
QUICKJS = [SIM / "prelude.c", *[SIM / f"{n}.o" for n in "quickjs libregexp libunicode dtoa".split()], JSON / "cJSON.c"]
FLAGS = ["-std=gnu17", "-O1", "-g", "-fno-strict-aliasing", "-w", "-DCJS_NG", "-DFP_NO_TTF", '-DROOT="fs"']
CALM = ["setarch", "-R"] if os.environ.get("TSAN") and shutil.which("setarch") else []      # "unexpected memory mapping": an older ThreadSanitizer needs addresses that aren't random
ready = unittest.skipUnless((JSON / "cJSON.c").exists() and (SIM / "quickjs.o").exists(), "no cJSON, or no parts from sim/build.sh")


@ready
class Prog(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        d = cls.d = pathlib.Path(cls.dir.name)
        check = "thread" if os.environ.get("TSAN") else "address,undefined"
        subprocess.run(["gcc", *FLAGS, f"-fsanitize={check}", "-include", HERE / "prog/stubs/compat.h", f"-I{HERE/'prog/stubs'}",
                        *[f"-I{p}" for p in (CANVAS, CANVAS / "include", CANVAS / "third_party/quickjs", HANA, HANA / "include", JSON)], HERE / "prog/harness.c", HANA / "hana_store.c",
                        *ENGINE, *[HANA / f"hana_{n}.c" for n in "car trend rules csv raw decode guard all pack".split()], *QUICKJS, "-lm", "-lz", "-lpthread", "-o", d / "prog"], check=True)

    def go(self, *a, folder=None):
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            r = subprocess.run([*CALM, self.d / "prog", *a], cwd=folder or w, capture_output=True, text=True, errors="replace", timeout=300, env=dict(os.environ, HANASIM_FONTS=FONTS, ASAN_OPTIONS="detect_leaks=0", UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1", TSAN_OPTIONS="exitcode=0"))
        if os.environ.get("TSAN"): print(r.stderr[-6000:])
        self.assertIn("ok ", r.stdout, r.stderr[-3000:])
        self.assertNotIn("NG ", r.stdout, r.stdout)
        self.assertEqual(r.returncode, 0, r.stdout[-1500:] + r.stderr[-3000:])


for name in ("dead", "back", "sample", "busy", "many", "names", "words", "put", "load", "crash", "start", "touch", "limits", "pages", "short", "hw", "get", "demo", "away"): setattr(Prog, f"test_{name}", lambda self, n=name: self.go(n))
Prog.test_stress = lambda self: self.go("stress", os.environ.get("STRESS", "20"))


@ready
class Whole(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        sys.path.insert(0, str(HERE)); sys.dont_write_bytecode = True
        import othercar, test_car
        cls.dir = tempfile.TemporaryDirectory()
        d = cls.d = pathlib.Path(cls.dir.name)
        test_car.car(d / "leaf.txt")
        othercar.write(d / "petrol.txt", othercar.Car(1, "petrol"), othercar.Journey(1500, 1, "petrol"))
        parts = "board motion guard prog car main collect garage pack all hill nmea gps elm raw decode csv rules trend store".split()
        # whole.c stands in front of sim.c: what it defines counts, although sim.c has stand-ins of its own for the same parts
        subprocess.run(["gcc", *FLAGS, "-DCONFIG_MUSE_GADGET_BLE_STANDALONE=1", "-DRTC_NOINIT_ATTR=", "-DC2D_BIG=1", "-Wl,--allow-multiple-definition", "-Wl,--wrap=time", "-Wl,--wrap=settimeofday", "-Wl,--wrap=fsync",
                        *[f"-I{p}" for p in (HERE / "prog/screen", CANVAS / "include", CANVAS, CANVAS / "third_party/quickjs", HERE / "car", HERE / "car/stub", HANA, HANA / "include", JSON, HERE / "prog/stubs", HERE / "boards/stubs")],
                        HERE / "prog/whole.c", *[HANA / f"hana_{n}.c" for n in parts], *ENGINE, HERE / "car/sim.c", *QUICKJS, "-lz", "-lm", "-o", d / "whole"], check=True)

    def go(self, scene, car="leaf", look=lambda folder: None):
        with tempfile.TemporaryDirectory(dir=self.d) as w:
            r = subprocess.run([self.d / "whole", scene, self.d / f"{car}.txt"], cwd=w, capture_output=True, text=True, errors="replace", timeout=300, env=dict(os.environ, HANASIM_FONTS=FONTS, TZ="JST-9", FOUND="leaf" if car == "leaf" else ""))
            self.assertIn("ok ", r.stdout, r.stderr[-3000:])
            self.assertEqual((r.returncode, [l for l in r.stdout.splitlines() if l.startswith("NG")]), (0, []), r.stdout + r.stderr[-2000:])
            return look(pathlib.Path(w) / "fs/q")

    # who may touch what
    def test_first_connection(self): self.go("first_use")
    def test_update_standard(self): self.go("update_standard")
    def test_update_muse(self): self.go("update_muse")
    def test_update_phone(self): self.go("update_phone")
    def test_restart_standard(self): self.go("restart_standard")
    def test_restart_custom(self): self.go("restart_custom")
    def test_restart_no_touch(self): self.go("restart_no_touch")
    def test_first_screen_voice_gestures(self): self.go("first_strip"); self.go("first_edge")
    def test_double_tap_consumed(self): self.go("consumed_double")
    def test_double_tap_rejected(self): self.go("not_double")
    def test_double_tap_first(self): self.go("first_double")
    def test_double_tap_standard(self): self.go("standard_double")
    def test_double_tap_custom(self): self.go("custom_double")
    def test_double_tap_talk_button(self): self.go("talk_button_double")
    def test_double_tap_notice(self): self.go("notice_double")
    def test_double_tap_script(self): self.go("script_double")
    def test_a_program_is_no_finger(self): self.go("strange_finger"); self.go("strange_driver", "petrol")
    def test_a_touch_chip_nobody_knows(self): self.go("unknown_touch", "petrol")
    def test_a_question_has_to_be_readable(self): self.go("parked_question", "petrol"); self.go("approval")
    def test_setting_up_again(self): self.go("setting_up_again"); self.go("without_a_strip")

    # what the driver is told
    def test_an_alert_is_seen(self): self.go("alert_in_a_talk"); self.go("alert_under_the_question", "petrol"); self.go("touched_away")
    def test_one_after_the_other(self): self.go("two_alerts")
    def test_a_new_car(self): self.go("a_new_car", "petrol")
    def test_nothing_out_of_date(self): self.go("old_news"); self.go("newest_notice")
    def test_whose_alert_is_it(self): self.go("one_for_both"); self.go("sly")
    def test_over_a_dim_page(self): self.go("over_a_dim_page")
    def test_an_alert_set_again_and_again(self): self.go("set_again")
    def test_an_alert_has_its_value_read(self): self.go("alert_on_the_motor")

    # how old a value may get
    def test_nothing_flickers(self): self.go("nothing_flickers")
    def test_not_read_because_nobody_wants_it(self): self.go("turned_away"); self.go("evening")
    def test_steering_on_the_road(self): self.go("only_in_p")
    def test_a_computer_stops_answering(self):
        parts = self.go("computer_stops", look=lambda q: [gzip.open(f, "rt").read() if f.suffix == ".gz" else f.read_text() for f in sorted(q.glob("log-raw*"))])
        late = [p for p in parts if "is left alone" in p]                      # its head tells it: it was begun after that
        self.assertEqual(len(late), 1)
        self.assertGreater(late[0].count("0.0,797,"), 20)
        self.assertNotIn("79B,", late[0], "the old answers of that computer don't stand at the head of the new file as if they were known")


if __name__ == "__main__":
    unittest.main()
