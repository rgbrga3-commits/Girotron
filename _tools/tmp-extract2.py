#!/usr/bin/env python3
import pathlib, re
f = '/tmp/ahdiag1-ram.bin'
b = pathlib.Path(f).read_bytes()
print('bytes', len(b))
pats = [rb'ahci:[^\x00\n]{0,120}']
seen = {}
order = []
for m in re.finditer(pats[0], b):
    line = m.group(0).decode('utf-8', 'replace').strip()
    if line not in seen:
        seen[line] = 0
        order.append(line)
    seen[line] += 1
print('=== linhas ahci: distintas (%d)' % len(order))
for line in order[:300]:
    print('%4dx %s' % (seen[line], line))
