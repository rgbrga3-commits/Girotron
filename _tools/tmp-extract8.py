#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag5-ram.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=25):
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
show(rb"Can't open /dev/c0d[01]p0[^\x00\n]{0,60}")
show(rb'Read error[^\x00\n]{0,60}')
show(rb'GiroTron: (c0d0 abre|particoes do disco SATA|a devolver)[^\x00\n]{0,80}')
show(rb'c0d1p0[^\x00\n]{0,50}')
