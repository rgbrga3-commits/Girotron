#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/hd2-ram.bin'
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
show(rb'2026-12-13T1[0-9]:[0-9][0-9]:[0-9][0-9][^\x00\n]{0,95}', label='boot log ISO 1x')
show(rb'desktop loop: iter=[0-9]+[^\x00\n]{0,70}', label='desktop loop')
show(rb'desktop heartbeat[^\x00\n]{0,70}', label='heartbeat')