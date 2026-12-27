#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahclean3-ram3.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=80):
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
show(rb'dev\|HD [^\x00\n]{0,130}')
show(rb'SONDA HD [^\x00\n]{0,130}')
show(rb'vol\|[^\x00\n]{0,130}')
show(rb'[^\x00\n]{0,30}MONTA[^\x00\n]{0,60}')
