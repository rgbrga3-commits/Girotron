#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag9-ram.bin'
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
show(rb'GiroTron: (iniciando ahci|ahci ativo|particoes do disco SATA|c0d0 abre|ahci sem disco|at_wini ja|at_wini nao le|HDC startup)[^\x00\n]{0,90}')
show(rb"Can't open /dev/c0d[01]p0[^\x00\n]{0,70}")
show(rb'ahci: (init|open minor|part|sum|prdt|ptrans|xfer)[^\x00\n]{0,80}')
show(rb'dd: (Can\'t|Read error)[^\x00\n]{0,80}')
