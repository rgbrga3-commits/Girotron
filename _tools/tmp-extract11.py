#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag5-ram4.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=60):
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
show(rb'dev\|HD c0d1[^\x00\n]{0,120}')
show(rb'dev\|HD c0d0[^\x00\n]{0,120}')
show(rb'src\|HD c0d[^\x00\n]{0,80}')
show(rb'/dev/c0d1p[0-9] [^\x00\n]{0,80}')
show(rb'HD c0d1p[0-9][^\x00\n]{0,100}')
