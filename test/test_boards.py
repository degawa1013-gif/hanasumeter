#!/usr/bin/env python3
"""持っていない機種も含めて、全部の機種の「見分け・電源の入れ方・明かり・振動・音・電池・タッチ・加速度」を、部品のまね（boards/fake_chips.c）を相手に確かめる。
番地の中身がでたらめな状態からの起動、ときどき返事をしない線、知らない電源の部品も試す。実機での確認の代わりにはならない（docs/BOARDS.md）。"""
import pathlib, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"
JSON = HERE.parent / "managed_components/espressif__cjson/cJSON"


@unittest.skipUnless((JSON / "cJSON.h").exists(), "cJSON が無い（1 度ファームを組むと managed_components に入る）")
class Boards(unittest.TestCase):
    def go(self, *flags):
        with tempfile.TemporaryDirectory() as d:
            exe = pathlib.Path(d) / "b"
            subprocess.run(["gcc", "-std=gnu17", "-O1", "-g", "-fsanitize=address,undefined", "-Wall", "-Wextra", "-Werror", "-Wno-unused-parameter", "-Wno-missing-field-initializers", *flags,
                            f"-I{HERE / 'boards/stubs'}", f"-I{HERE / 'boards'}", f"-I{HANA / 'include'}", f"-I{HANA}", f"-I{JSON}", HERE / "boards/harness.c", HERE / "boards/fake_chips.c",
                            *[HANA / f"hana_{n}.c" for n in ("chips", "motion", "board")], "-lm", "-o", exe], check=True)
            r = subprocess.run([exe], capture_output=True, text=True, timeout=300)
        self.assertEqual(r.returncode, 0, r.stdout[-6000:] + r.stderr[-3000:])
        print(r.stdout.splitlines()[-1])

    def test_core2_family(self): self.go()
    def test_cores3_family(self): self.go("-DCONFIG_IDF_TARGET_ESP32S3=1")


if __name__ == "__main__":
    unittest.main()
