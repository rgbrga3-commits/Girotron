#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag3-ram.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=40):
    seen = {}
    order = []
    for m in re.finditer(pat, b):
        line = m.group(0).decode('utf-8', 'replace').strip()
        if line not in seen:
            seen[line] = 0; order.append(line)
        seen[line] += 1
    print('--- padrao:', pat[:40], 'distintas:', len(order))
    for line in order[:limit]:
        print('%4dx %s' % (seen[line], line))
show(rb'c0d[0-9]p[0-9][^\x00\n]{0,60}')
show(rb'OPEN=[^\x00\n]{0,60}')
show(rb'GiroTron: [^\x00\n]{0,120}')
