#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/rt1-ram.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=40):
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
show(rb'a tentar ahci[^\x00\n]{0,60}')
show(rb'particoes do disco SATA[^\x00\n]{0,40}')
show(rb'HDC startup worker[^\x00\n]{0,40}')
show(rb'at_wini ja[^\x00\n]{0,50}')
show(rb'ahci ativo[^\x00\n]{0,40}')
show(rb'SATA \(particoes[^\x00\n]{0,40}')
show(rb'iniciando ahci[^\x00\n]{0,40}')
show(rb'AGUARDANDO[^\x00\n]{0,40}')
show(rb'auto-usb0[^\x00\n]{0,30}')
show(rb'girotron_hdc_raw_device[^\x00\n]{0,40}')
show(rb'HDC service active[^\x00\n]{0,40}')