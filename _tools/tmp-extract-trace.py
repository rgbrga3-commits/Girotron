#!/usr/bin/env python3
import pathlib, sys
f = '/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/--help'
b = pathlib.Path(f).read_bytes()
print('bytes', len(b))
for needle in [b'ahci: init', b'ahci: intr', b'ahci: timeout', b'ahci: wait', b'ahci: issue', b'ahci: open', b'ahci: porta', b'ahci: id ', b'ahci: connect']:
    n = b.count(needle)
    print(needle.decode(), '->', n)
# despejar todas as linhas ahci: distintas por ordem de aparecimento
seen = []
pos = 0
while True:
    i = b.find(b'ahci:', pos)
    if i < 0:
        break
    j = b.find(b'\n', i)
    if j < 0:
        j = i + 120
    line = b[i:j].decode('utf-8', 'replace').strip()
    if line not in seen:
        seen.append(line)
    pos = i + 6
print('=== linhas distintas (%d)' % len(seen))
for line in seen[:220]:
    print(line)
