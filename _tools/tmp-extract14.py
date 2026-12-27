#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag14-ram.bin'
b = pathlib.Path(f).read_bytes()
def show(pat, limit=35):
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
show(rb'run_with_timeout[^\x00\n]{0,80}')
show(rb'(dd: [^\x00\n]{0,80})')
show(rb'(service up .{0,60}|service down .{0,60})')
show(rb'GiroTron: (at_wini ja|at_wini nao|ahci ativo|iniciando ahci|HDC startup)[^\x00\n]{0,80}')
show(rb"(Can't open /dev/c0d[01][^\x00\n]{0,60})")
show(rb'(probe_disk[^\x00\n]{0,60})')
