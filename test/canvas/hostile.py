#!/usr/bin/env python3
"""Every program of hostile.js, one by one, in a hanasim built with memory checks (test/test_canvas.py builds one and runs this). NG: it crashed, it never ended, or a check spoke up.
Usage: hostile.py HANASIM [part of a name] [-v]"""
import concurrent.futures as cf, os, pathlib, re, subprocess, sys, tempfile, time
HERE = pathlib.Path(__file__).resolve().parent
words = [a for a in sys.argv[1:] if a != "-v"]
sim, pick = words[0], words[1] if len(words) > 1 else ""
cases = [(m[1].strip(), m[2]) for m in re.finditer(r"^//// (.*?)\n(.*?)(?=^//// |\Z)", (HERE / "hostile.js").read_text(), re.M | re.S) if pick in m[1]]
env = dict(os.environ, HANASIM_FONTS=os.environ.get("HANASIM_FONTS") or str(HERE.parents[1] / "components/canvas/fonts/fonts.bin"), ASAN_OPTIONS="detect_leaks=1:allocator_may_return_null=1:max_allocation_size_mb=300", UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
def one(c):
    name, code = c
    with tempfile.NamedTemporaryFile("w", suffix=".js", delete=False) as f: f.write(code)
    t = time.time()
    try: r = subprocess.run([sim, *(["--background"] if "[back]" in name else []), f.name], capture_output=True, text=True, errors="replace", timeout=150, env=env)
    except subprocess.TimeoutExpired: return name, "NG it never ended", 150
    finally: os.unlink(f.name)
    d = time.time() - t
    if r.returncode not in (0, 1) or "Sanitizer" in r.stderr or "runtime error" in r.stderr: return name, f"NG exit {r.returncode}: " + (re.findall(r"(ERROR: .*|SUMMARY: .*|.*runtime error.*)", r.stderr) or [r.stderr[-300:]])[0][:200], d
    m = re.search(r'"error": "(.*?)",', r.stdout)
    return name, "ok   " + (("stopped: " + m[1][:110]) if m else "it ran"), d
bad = 0
with cf.ThreadPoolExecutor(12) as ex:
    for n, r, d in ex.map(one, cases):
        bad += r.startswith("NG")
        if r.startswith("NG") or "-v" in sys.argv: print(f"{d:5.1f}s {n[:44]:44} {r}")
print(f"{len(cases)} programs, {bad} NG")
sys.exit(bool(bad))
