#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag3-ram2.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=30):
    seen = {}
    order = []
    for m in re.finditer(pat, b):
        line = m.group(0).decode('utf-8', 'replace').strip()
        if line not in seen:
            seen[line] = 0; order.append(line)
        seen[line] += 1
    print('---', pat, 'distintas:', len(order))
    for line in order[:limit]:
        print('%4dx %s' % (seen[line], line))
show(rb'c0d0p[0-9][^\x00\n]{0,40}')
show(rb'c0d1p[0-9][^\x00\n]{0,40}')
show(rb'GiroTron: (c0d0|at_wini|particoes)[^\x00\n]{0,110}')
