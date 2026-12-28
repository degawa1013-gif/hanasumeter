#!/usr/bin/env python3
"""gcda.py serial.log outdir : turns the GCDA lines of an instrumented run into the files GCC looks for.
__gcov_info_to_gcda() leaves out the object summary; without it GCC reads the counts but calls nothing hot or cold, so add one."""
import re, sys, os, struct
out = None; d = {}
for l in open(sys.argv[1], errors='replace'):
    l = l.strip()
    m = re.match(r'GCDAFILE (.*)', l)
    if m: out = d.setdefault(os.path.basename(m.group(1)), bytearray()); continue   # GCC's spelling of the path
    m = re.match(r'GCDA ([0-9a-f]+)$', l)
    if m and out is not None: out += bytes.fromhex(m.group(1))
for n, b in d.items():
    w = struct.unpack(f'<{len(b)//4}I', b); i = 4; top = 0; funcs = run = 0; live = False
    while i + 1 < len(w):
        tag, ln = w[i], struct.unpack('<i', struct.pack('<I', w[i + 1]))[0]
        if tag == 0: break
        if tag == 0x01000000: funcs += 1
        if tag == 0x01a10000 and ln > 0:
            c = [w[i + 2 + 2 * k] | w[i + 3 + 2 * k] << 32 for k in range(ln // 8)]; top = max(top, *c); run += any(c)
        i += 2 + (ln // 4 if ln > 0 else 0)
    s = struct.pack('<4I', 0xa1000000, 8, 1, min(top, 0xffffffff))
    open(os.path.join(sys.argv[2], n), 'wb').write(bytes(b[:16]) + s + bytes(b[16:])); print(n, len(b), 'bytes,', funcs, 'functions,', run, 'executed, largest count', top)
