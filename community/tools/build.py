#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""Puts the web player into one file, public/play/index.html: the frame's own script (host.js) and, as text, what it starts as a Worker
(acorn.js, data.js, names.js, the gadget's own components/canvas/prelude.js, runner.js). It runs strangers' programs in a frame without an origin,
so it must not depend on other files of the site."""
import pathlib, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent.parent
subprocess.run([sys.executable, str(HERE / "tools/make_data.py")], check=True, stdout=subprocess.DEVNULL)
SRC = HERE / "src/play"
read = lambda f: (SRC / f).read_text(encoding="utf-8").replace("</script", "<\\/script").replace("<!--", "<\\!--")
prelude = f"const prelude = () => {{\n{read(HERE.parent / 'components/canvas/prelude.js')}}};\n"      # runner.js runs it when a program starts
scripts = "".join(f'<script type="text/plain">\n{t}</script>\n' for t in (read("acorn.js"), read("data.js"), read("names.js"), prelude, read("runner.js"))) + f"<script>\n{read('host.js')}</script>\n"
out = HERE / "public/play/index.html"
out.parent.mkdir(parents=True, exist_ok=True)
out.write_text((SRC / "index.html").read_text(encoding="utf-8").replace("<!--scripts-->", scripts), encoding="utf-8")
print(out.relative_to(HERE), out.stat().st_size // 1024, "KB")
