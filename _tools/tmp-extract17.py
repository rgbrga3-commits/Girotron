#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/rt1-ram.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=120):
    seen = {}
    order = []
    for m in re.finditer(pat, b):
        line = m.group(0).decode('utf-8', 'replace').strip()
        if line not in seen:
            seen[line] = 0
            order.append(line)
        seen[line] += 1
    print('---', pat, 'distintas:', len(order))
    for line in order[:limit]:
        print('%4dx %s' % (seen[line], line))
show(rb'(?:sum|vol|dev|src)\|[^\x00\n]{0,140}')
show(rb'sonda-eolite: [^\x00\n]{0,80}')
show(rb'GiroTron: [^\x00\n]{0,90}')