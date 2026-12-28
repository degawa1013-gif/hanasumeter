#!/usr/bin/env python3
"""Lets memory run out at all kinds of places. It has to come back as a mistake of the program, without a crash and without touching memory that isn't there (memory checks are on).
Usage: starve.py FOLDER [rounds] [program.js ...]"""
import concurrent.futures as cf, os, pathlib, random, re, subprocess, sys
HERE = pathlib.Path(__file__).resolve().parent
C, OUT = HERE.parents[1] / "components/canvas", pathlib.Path(sys.argv[1]).resolve()
rounds, files = int(sys.argv[2]) if len(sys.argv) > 2 else 400, sys.argv[3:] or [str(HERE / "starve.js")]
OUT.mkdir(parents=True, exist_ok=True)
JS = C / "third_party/quickjs"
def obj(f): subprocess.run(["gcc", "-std=gnu11", "-O1", "-g", "-fsanitize=address", "-w", "-funsigned-char", "-fno-strict-aliasing", "-D_GNU_SOURCE", "-DNDEBUG", "-c", str(JS / f"{f}.c"), "-o", str(OUT / f"{f}.o")], check=True)
with cf.ThreadPoolExecutor(4) as ex: list(ex.map(obj, [f for f in ("quickjs", "libregexp", "libunicode", "dtoa") if not (OUT / f"{f}.o").exists() or (OUT / f"{f}.o").stat().st_mtime < (JS / f"{f}.c").stat().st_mtime]))
subprocess.run([str(C / "sim/build.sh"), str(OUT)], check=True, capture_output=True, env=dict(os.environ, SIM_FLAGS=f"-O1 -g -fsanitize=address,undefined -fno-omit-frame-pointer -DPOOL_FAIL {HERE}/starve.c"))
env = dict(os.environ, HANASIM_FONTS=os.environ.get("HANASIM_FONTS") or str(C / "fonts/fonts.bin"), ASAN_OPTIONS="detect_leaks=0:allocator_may_return_null=1", UBSAN_OPTIONS="halt_on_error=1:print_stacktrace=1")
def run(f, at=None, n=1):
    e = dict(env, FAIL_COUNT="1", **({"FAIL_AT": str(at), "FAIL_FOR": str(n)} if at else {}))
    return subprocess.run([str(OUT / "hanasim"), "--scene", "driving", "--seconds", "1.2", *(["--background"] if "/programs/" in f else []), f], capture_output=True, text=True, errors="replace", timeout=200, env=e)
total = {f: int(re.search(r"allocations (\d+)", run(f).stderr)[1]) for f in files}
rnd = random.Random(int(os.environ.get("SEED", "1")))
jobs = [(f, rnd.randint(2, total[f]) if k % 3 else rnd.randint(2, min(9000, total[f])), rnd.choice([1, 1, 2, 5, 40, 10 ** 9])) for k in range(rounds) for f in [rnd.choice(files)]]
bad = refused = 0
def one(j):
    try: return j, run(*j)
    except subprocess.TimeoutExpired: return j, None
with cf.ThreadPoolExecutor(14) as ex:
    for (f, at, n), r in ex.map(one, jobs):
        if r is None or r.returncode not in (0, 1) or "Sanitizer" in r.stderr or "runtime error" in r.stderr or not r.stdout.startswith("{"):
            bad += 1
            why = "it never ended" if r is None else " / ".join(re.findall(r"(?:ERROR: AddressSanitizer: [^(]*|.*runtime error.*|#[0-6] \S+ in \S+ \S+)", r.stderr)[:8]) or f"exit {r.returncode} {r.stderr[-200:]}"
            if bad <= int(os.environ.get("SHOW", "12")): print(f"NG FAIL_AT={at} FAIL_FOR={n} {pathlib.Path(f).name}: {why[:700]}")
        else: refused += r.returncode == 1
print(f"{rounds} rounds (a program allocates {min(total.values())} to {max(total.values())} times): {refused} ended as a mistake, {rounds - refused - bad} ran on, {bad} NG")
sys.exit(bool(bad))
