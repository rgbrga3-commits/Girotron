#!/usr/bin/env python3
"""Procura um texto num despejo de RAM e mostra as linhas (ordenadas).

Uso: tmp-ramfind.py <ram.bin> <padrao> [tamanho]
"""
import re
import sys

path = sys.argv[1]
pat = re.compile(sys.argv[2].encode("latin-1"))
size = int(sys.argv[3]) if len(sys.argv) > 3 else 160
seen = []
with open(path, "rb") as handle:
    tail = b""
    while True:
        chunk = handle.read(1 << 24)
        if not chunk:
            break
        data = tail + chunk
        for m in pat.finditer(data):
            text = data[m.start():m.start() + size].decode("latin-1")
            text = text.split("\n")[0][:size]
            if text not in seen:
                seen.append(text)
        tail = data[-4096:]
seen.sort()
for item in seen:
    print("  " + item.replace("\x00", "."))
print("total: %d" % len(seen))
