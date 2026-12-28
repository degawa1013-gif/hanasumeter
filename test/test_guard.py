#!/usr/bin/env python3
"""What programs may write to the gadget's own parts: nothing that destroys it (voltages, charging, switches of the power chip: every register x every value x every value of now), and nothing that blinds it (motion sensor, touch chip)."""
import pathlib, subprocess, tempfile, unittest
HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"


class Guard(unittest.TestCase):
    def test_guard(self):
        with tempfile.TemporaryDirectory() as d:
            exe = pathlib.Path(d) / "g"
            subprocess.run(["gcc", "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", f"-I{HANA/'include'}", HERE / "guard_harness.c", HANA / "hana_guard.c", "-o", exe], check=True)
            r = subprocess.run([exe], capture_output=True, text=True)
        self.assertEqual(r.stdout.splitlines()[-5:], ["core2-v1.1 ok", "core2-v1.0 ok", "cores3 ok", "unknown closed", "bad 0"], r.stdout[-1500:])


if __name__ == "__main__":
    unittest.main()
