#!/usr/bin/env python3
"""S44H: simbolo mais proximo de um endereco num `nm -n` (kernel).

Uso: python3 tmp-nm-find.py <ficheiro.nm> <endereco-hex> [...]
"""
import sys

lines = []
for raw in open(sys.argv[1], errors="replace"):
    parts = raw.split()
    if len(parts) >= 3 and len(parts[0]) == 8:
        try:
            lines.append((int(parts[0], 16), parts[2]))
        except ValueError:
            pass
lines.sort()

for arg in sys.argv[2:]:
    addr = int(arg, 16)
    best = None
    for value, name in lines:
        if value <= addr:
            best = (value, name)
        else:
            break
    if best:
        print("%08x -> %s + 0x%x" % (addr, best[1], addr - best[0]))
    else:
        print("%08x -> (fora)" % addr)
