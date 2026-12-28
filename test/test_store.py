#!/usr/bin/env python3
"""本体の記憶があふれたとき、何から消すか。走行の記録は、プログラムの記録（hana.log）より後まで残す。"""
import pathlib, subprocess, tempfile, unittest

HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE.parent / "components" / "hana"
STUBS = {
    "esp_littlefs.h": "#include <stddef.h>\ntypedef struct { const char *base_path, *partition_label; int format_if_mount_failed; } esp_vfs_littlefs_conf_t;\n#define ESP_OK 0\nint esp_littlefs_info(const char *, size_t *, size_t *);\n"
                      "#define esp_vfs_littlefs_register(c) ((void)(c), 0)\n#define esp_vfs_littlefs_unregister(p) ((void)0)\n",
    "esp_log.h": "#define ESP_LOGI(t, ...) ((void)(t))\n#define ESP_LOGW(t, ...) ((void)(t))\n#define ESP_LOGE(t, ...) ((void)(t))\n",
    "esp_heap_caps.h": "#include <stdlib.h>\n#define MALLOC_CAP_SPIRAM 0\n#define MALLOC_CAP_8BIT 0\n#define heap_caps_malloc(n, c) malloc(n)\n#define heap_caps_calloc(a, b, c) calloc(a, b)\n",
    "freertos/FreeRTOS.h": "#include <stdint.h>\n#include <stdio.h>\n#define strlcpy(d, s, n) snprintf(d, n, \"%s\", s)\n",
    "nvs.h": (HERE / "prog/stubs/nvs.h").read_text(),
    "freertos/task.h": "#define pdMS_TO_TICKS(t) (t)\n#define vTaskDelay(t) ((void)(t))\n",
    "freertos/semphr.h": "#include <stdlib.h>\ntypedef int *SemaphoreHandle_t;\n#define xSemaphoreCreateMutex() calloc(1, 4)\n#define xSemaphoreTake(a, b) ((void)(a))\n#define xSemaphoreGive(a) ((void)(a))\n#define portMAX_DELAY 0\n",
}


class Store(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.dir = tempfile.TemporaryDirectory()
        d = cls.d = pathlib.Path(cls.dir.name)
        for n, t in STUBS.items():
            (d / "stub" / n).parent.mkdir(parents=True, exist_ok=True)
            (d / "stub" / n).write_text(t)
        subprocess.run(["gcc", "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Wno-missing-field-initializers", "-Wno-format-truncation", "-Wno-unused-parameter", "-D_GNU_SOURCE", '-DROOT="fs"', "-g", "-fsanitize=address,undefined", f"-I{d/'stub'}", f"-I{HANA/'include'}",
                        HERE / "store_harness.c", HANA / "hana_store.c", "-o", d / "store"], check=True)

    def go(self, *a):
        subprocess.run(["rm", "-rf", self.d / "fs"], check=True)
        (self.d / "fs").mkdir()
        r = subprocess.run([self.d / "store", *map(str, a)], cwd=self.d, capture_output=True, text=True, env={"ASAN_OPTIONS": "detect_leaks=0"})
        self.assertEqual(r.returncode, 0, r.stderr[-2000:])
        return r.stdout, sorted(p.name for p in (self.d / "fs/q").iterdir())

    def test_a_raw_part_that_could_not_be_compressed_is_sent(self):
        import re
        most = int(re.search(r"#define PART_BYTES \((\d+) \* 1024\)", (HANA / "hana_collect.c").read_text())[1]) * 1024
        self.assertEqual(self.go("big", most), (f"1 1 {most}\n", ["log-raw@20261226-160000-000.csv"]))
        self.assertEqual(self.go("big", 1 << 20), ("1 0 0\n", []))                          # something is wrong with it: it doesn't hold up the others

    def test_leftovers_of_a_soak_are_thrown_away(self):
        """偽の車での試験の残りは、本番の本体が送らずに捨てる。本物の記録は残る"""
        subprocess.run(["rm", "-rf", self.d / "fs"], check=True)
        q = self.d / "fs/q"
        q.mkdir(parents=True)
        keep = ["20261226-160000-0000.csv", "log-raw@20261226-160000-000.csv.gz", "charge-20261226-160000.json", "log-taxi20@20261226-1.csv", "noclock-000001-0000.csv"]
        for n in [*keep, "x20261225-041000-0001.csv", "x20261225-041000-0002.tmp", "log-raw@x20261225-041000-000.csv.gz", "charge-x20261225-041000.json"]: (q / n).write_text("1\n")
        subprocess.run([self.d / "store", "nothing"], cwd=self.d, env={"ASAN_OPTIONS": "detect_leaks=0"})
        self.assertEqual(sorted(p.name for p in q.iterdir() if p.stat().st_size == 2), sorted(keep))

    def test_program_logs_go_first(self):
        drives = [f for f in self.go("drive", 8, 0)[1] if f.startswith("2026")]
        for logs in (1, 3):
            with self.subTest(logs):
                f = self.go("drive", 8, logs)[1]
                self.assertEqual([x for x in f if x.startswith("2026")], drives, "a drive was dropped although there were logs to drop")
                kept = [x for x in f if x.startswith("log-")]
                self.assertTrue(kept)
                self.assertGreater(min(x.split("@")[1] for x in kept), "20261224-0", "the newest logs are the ones that stay")

    def test_then_the_oldest_drives(self):
        f = self.go("drive", 40, 0)[1]
        self.assertGreater(len(f), 100)
        self.assertNotIn("20261224-000000-0000.csv", f)
        self.assertTrue(f[-1].startswith("20261224-39"))

    def test_small_files(self):
        out = self.go("files")[0].split()
        self.assertEqual(out[0], str(12288 + 4096))
        self.assertEqual(out[1], str(12288 + 4096 + 8192))
        self.assertIn(out[2], ("f-1", "f-2"))
        self.assertEqual(out[3:], ["5000", "-1"])


if __name__ == "__main__":
    unittest.main()
