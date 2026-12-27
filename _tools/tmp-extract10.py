#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag5-ram3.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=40):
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
show(rb'SONDA HD c0d1p[0-9][^\x00\n]{0,130}')
show(rb'SONDA HD c0d0p[0-9][^\x00\n]{0,130}')
show(rb'VOLUMES:[^\x00\n]{0,160}')
show(rb'GiroTron: (particoes do disco SATA acessiveis|c0d0 abre|ahci sem disco)[^\x00\n]{0,80}')
