#!/usr/bin/env python3
import pathlib, re, sys
f = sys.argv[1] if len(sys.argv) > 1 else '/tmp/ahdiag7-ram.bin'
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
show(rb'iniciando ahci[^\x00\n]{0,60}')
show(rb'ahci: (init|part|xfer)[^\x00\n]{0,80}')
show(rb'part base[^\x00\n]{0,40}')
show(rb'xfer[^\x00\n]{0,40}')
show(rb'service ahci[^\x00\n]{0,300}')
print('--- CONTEM string part base:', b'part base' in b, '| xfer ret:', b'xfer ret' in b)
print('--- CONTEM DEVIO diag:', b'diag debugcon' in b, '| io 402:', b'402' in b)
