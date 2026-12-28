#!/usr/bin/env python3
"""画面の文字を作る（hana_ui.c に出てくる字だけ）。Noto Sans CJK JP（SIL OFL 1.1）。要: npx（lv_font_conv）、fontTools。"""
import pathlib, re, subprocess, tempfile
from fontTools.ttLib import TTCollection
HERE = pathlib.Path(__file__).resolve().parent
HANA = HERE / "components" / "hana"
src = (HANA / "hana_ui.c").read_text() + (HANA / "hana_rules.c").read_text()
jp = "".join(sorted({c for s in re.findall(r'"((?:[^"\\]|\\.)*)"', src) for c in s if ord(c) > 0x7e}))
# Muse が送ってくる言葉用: JIS 第 1 水準の漢字・かな・記号
text = "".join(bytes([r + 0xA0, c + 0xA0]).decode("euc_jp", "ignore") for r in [1, 2, 3, 4, 5, *range(16, 48)] for c in range(1, 95)) + "%℃→"
text = "".join(sorted({c for c in text if ord(c) > 0x7e}))
with tempfile.TemporaryDirectory() as d:
    for weight, jobs in {"Bold": [("big", 72, "0123456789.-", ""), ("mid", 28, "", "0x20-0x7e"), ("title", 28, "ここを押して承認", "")], "Regular": [("jp", 16, jp, "0x20-0x7e"), ("text", 26, text, "0x20-0x7e")]}.items():
        col = TTCollection(f"/usr/share/fonts/opentype/noto/NotoSansCJK-{weight}.ttc")
        font = next(f for f in col.fonts if f["name"].getDebugName(1).startswith("Noto Sans CJK JP"))
        otf = f"{d}/{weight}.otf"
        font.save(otf)
        for name, size, symbols, rng in jobs:
            cmd = ["npx", "--yes", "lv_font_conv@1.5.3", "--font", otf, "--size", str(size), "--bpp", "2" if name == "text" else "4", "--format", "lvgl", "--no-compress",
                   "--lv-include", "lvgl.h", "--lv-font-name", f"hana_font_{name}", "-o", str(HANA / f"hana_font_{name}.c")]
            if rng: cmd += ["-r", rng]
            if symbols: cmd += ["--symbols", symbols]
            subprocess.run(cmd, check=True)
            out = HANA / f"hana_font_{name}.c"      # 見出しに、作った PC の場所を残さない
            out.write_text(re.sub(r"^ \* Opts: .*$", " * fonts.py が作る。Noto Sans CJK JP（SIL Open Font License 1.1）", out.read_text(), count=1, flags=re.M))
print(len(jp), "字")
