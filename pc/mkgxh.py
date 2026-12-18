#!/usr/bin/env python3
"""Makes pc/include/ogc/gx.h from libogc2's gx.h: the inline functions that write to the
graphics chip's FIFO become plain prototypes, implemented by gxemu.c on a PC."""
import re, sys
src = open(sys.argv[1]).read()
out, i, n = [], 0, 0
pat = re.compile(r'^static inline ([^{;\n]*?\b(GX_\w+)\s*\([^)]*\))\s*\{', re.S | re.M)
while True:
    m = pat.search(src, i)
    if not m: out.append(src[i:]); break
    out.append(src[i:m.start()])
    depth, j = 1, m.end()
    while depth:
        if src[j] == '{': depth += 1
        elif src[j] == '}': depth -= 1
        j += 1
    out.append(m.group(1).strip() + ';')
    n += 1; i = j
s = ''.join(out)
open(sys.argv[2], 'w').write('/* made by pc/mkgxh.py from libogc2\'s gx.h for PC test builds */\n' + s)
print('inline functions turned into prototypes:', n)
