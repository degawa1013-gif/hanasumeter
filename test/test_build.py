#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""What build.sh hands to ESP-IDF, with stand-ins for git and idf.py: which settings, into which folder, and that an update writes the parts of a firmware one by one (idf.py flash) and never erases."""
import json, os, pathlib, re, shutil, subprocess, sys, tempfile, unittest

ROOT = pathlib.Path(__file__).resolve().parent.parent


class Build(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        d = self.d = pathlib.Path(self.tmp.name)
        self.home, self.src, tools, sdk = d / "home", d / "src", d / "tools", d / "sdk/esp32"
        (self.src / "components/hana/include").mkdir(parents=True); tools.mkdir(); self.home.mkdir(); sdk.mkdir(parents=True)
        for f in ("build.sh", "sdkconfig.hana", "sdkconfig.core2", "sdkconfig.cores3", "sdkconfig.ble", "sdk-ble.patch", "components/hana/include/hana.h"): shutil.copy(ROOT / f, self.src / f)
        (self.src / "tools").mkdir(); (self.src / "tools/room.py").write_text("import os, sys; print('room is asked for'); sys.exit(int(os.environ.get('FULL', '0')))\n")
        (sdk / "sdkconfig.defaults").touch(); (sdk / "sdkconfig.defaults.esp32").touch()
        commit = re.search(r"^SDK_COMMIT=(\w+)", (ROOT / "build.sh").read_text(), re.M)[1]
        for name, text in (("git", f'case "$*" in *rev-parse*) echo {commit};; esac'), ("idf.py", 'printf "%s\\n" "$@"')):
            (tools / name).write_text("#!/bin/sh\n" + text + "\n"); (tools / name).chmod(0o755)

    def tearDown(self): self.tmp.cleanup()

    def go(self, *a, **env):
        r = subprocess.run(["bash", "./build.sh", *a], cwd=self.src, capture_output=True, text=True, env={"PATH": f"{self.d / 'tools'}:{os.environ['PATH']}", "HOME": str(self.home), "MUSE_SDK": str(self.d / "sdk"), **env})
        self.assertEqual(r.returncode, 0, r.stderr)
        return r.stdout.splitlines(), r.stderr

    def token(self):
        t = self.home / ".config/muse-gadgets/sdkconfig.sdk_token"
        t.parent.mkdir(parents=True); t.write_text("# invented\n")
        return str(t)

    def test_an_update_over_usb(self):
        t = self.token()
        a, said = self.go("flash", "/dev/ttyACM7")
        self.assertEqual(a[-5:], ["-p", "/dev/ttyACM7", "-b", "230400", "flash"])
        self.assertFalse([x for x in a if "erase" in x])
        self.assertEqual(a[a.index("-B") + 1], f"{self.home}/.cache/hanasumeter/ble-private")
        self.assertTrue(next(x for x in a if x.startswith("-DSDKCONFIG_DEFAULTS=")).endswith(";" + t))
        self.assertNotIn("token", said)

    def test_no_room_for_the_letters(self):
        """a firmware whose constants leave no room for fonts.bin shows no page at all (tools/room.py). It is never written"""
        self.token(); a, _ = self.go("flash", "/dev/ttyACM7"); self.assertLess(a.index("build"), a.index("room is asked for")); self.assertLess(a.index("room is asked for"), a.index("flash"))
        r = subprocess.run(["bash", "./build.sh", "flash", "/dev/ttyACM7"], cwd=self.src, capture_output=True, text=True, env={"PATH": f"{self.d / 'tools'}:{os.environ['PATH']}", "HOME": str(self.home), "MUSE_SDK": str(self.d / "sdk"), "FULL": "1"})
        self.assertNotEqual(r.returncode, 0); self.assertNotIn("flash", r.stdout.split())

    def test_a_build_that_fails(self):
        """it ends there: build.sh doesn't say that all is well, looks at no older firmware in the folder, and writes nothing"""
        self.token(); (self.d / "tools/idf.py").write_text('#!/bin/sh\nfor a; do :; done; echo "$a"; [ "$a" != build ]\n')
        for what in (["build"], ["flash", "/dev/ttyACM7"]):
            r = subprocess.run(["bash", "./build.sh", *what], cwd=self.src, capture_output=True, text=True, env={"PATH": f"{self.d / 'tools'}:{os.environ['PATH']}", "HOME": str(self.home), "MUSE_SDK": str(self.d / "sdk")})
            self.assertNotEqual(r.returncode, 0); self.assertEqual(r.stdout.split(), ["build"])

    def test_what_writes_nothing_needs_no_build(self):
        self.token()
        for what in ("monitor", "size", "fullclean"): a, _ = self.go(what); self.assertNotIn("build", a); self.assertNotIn("room is asked for", a); self.assertEqual(a[-1], what)

    def test_how_the_windows_are_counted(self):
        """tools/room.py reads the finished files: 24 windows of constants and 41 of letters are one too many"""
        import struct
        def folder(constants, letters):
            f = self.d / f"b{constants}-{letters}"; f.mkdir(); part = lambda at, n: struct.pack("<II", at, n) + bytes(n)
            (f / "app.bin").write_bytes(b"\xe9\x03" + bytes(22) + part(0x3F400020, constants) + part(0x3FFB0000, 64) + part(0x400D0020, 4096)); (f / "fonts.bin").write_bytes(bytes(letters))
            (f / "flasher_args.json").write_text(json.dumps({"extra_esptool_args": {"chip": "esp32"}, "flash_files": {"0x20000": "app.bin", "0x420000": "fonts.bin"}})); return f
        go = lambda *a: subprocess.run([sys.executable, ROOT / "tools/room.py", folder(*a)], capture_output=True, text=True)
        W = 0x10000
        r = go(24 * W - 0x20, 40 * W); self.assertEqual(r.returncode, 0, r.stderr); self.assertIn("24 windows of 64 KB for the firmware, 40 for the letters, 0 of 64 left", r.stdout)
        r = go(24 * W - 0x1F, 40 * W); self.assertEqual(r.returncode, 1); self.assertIn("THE LETTERS DON'T FIT", r.stderr)
        f = folder(30 * W - 0x20, 0); (f / "flasher_args.json").write_text(json.dumps({"extra_esptool_args": {"chip": "esp32"}, "flash_files": {"0x20000": "app.bin"}}))      # TRANSPORT=wifi has no letters of its own
        r = subprocess.run([sys.executable, ROOT / "tools/room.py", f], capture_output=True, text=True); self.assertEqual(r.returncode, 0, r.stderr); self.assertIn("0 for the letters, 34 of 64 left", r.stdout)

    def test_for_others_there_is_no_token_in_it(self):
        t = self.token()
        a, said = self.go(PUBLIC="1")
        self.assertNotIn(t, " ".join(a)); self.assertNotIn("token", said)
        version = re.search(r'^#define HANA_VERSION "(.*)"', (ROOT / "components/hana/include/hana.h").read_text(), re.M)[1]
        self.assertIn(f"-DPROJECT_VER={version}", a)

    def test_a_missing_token_is_told(self):
        """without it everything works but the pairing, and why says only the gadget's serial console"""
        _, said = self.go()
        self.assertIn("sdkconfig.sdk_token", said); self.assertIn("pair", said)


if __name__ == "__main__": unittest.main()
