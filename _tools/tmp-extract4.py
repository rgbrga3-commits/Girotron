#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag2-ram.bin'
b = pathlib.Path(f).read_bytes()
# linhas de registo do rc / hdc guardadas na RAM-disk
pats = [rb'GiroTron: [^\x00\n]{0,140}', rb'ahci[^\x00\n]{0,120}']
seen = {}
order = []
for pat in pats:
    for m in re.finditer(pat, b):
        line = m.group(0).decode('utf-8', 'replace').strip()
        if line not in seen:
            seen[line] = 0
            order.append(line)
        seen[line] += 1
print('=== distintas (%d) ultimas 60:' % len(order))
for line in order[-60:]:
    print('%4dx %s' % (seen[line], line))
