#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag3-ram2.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=50):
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
# Erros do dd / da sonda guardados no rc_error_log e no hdc.log (RAM-disk)
show(rb'dd:[^\x00\n]{0,120}')
show(rb'[^\x00\n]{0,40}c0d0p0[^\x00\n]{0,80}')
show(rb'(erro|falhou|ENXIO|errno 6)[^\x00\n]{0,100}')
