#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/hd1-ram.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=200, label=None):
    seen = {}
    order = []
    for m in re.finditer(pat, b):
        line = m.group(0).decode('utf-8', 'replace').strip()
        if line not in seen:
            seen[line] = 0
            order.append(line)
        seen[line] += 1
    print('---', label or pat, 'distintas:', len(order))
    for line in order[:limit]:
        print('%3dx %s' % (seen[line], line))
# cronologia do boot log (ISO timestamp)
show(rb'2026-12-13T0[89]:[0-9][0-9]:[0-9][0-9][^\x00\n]{0,90}', label='boot log ISO 08/09')
# estado do worker do HDC (runtime, sem aspas)
show(rb'GiroTron: HDC [a-z][^\x00\n]{0,70}', label='HDC runtime')
show(rb'ativo \(ahci\)[^\x00\n]{0,20}', label='ativo(ahci)')
show(rb'SATA \(particoes acessiveis\)[^\x00\n]{0,10}', label='SATA(part)')