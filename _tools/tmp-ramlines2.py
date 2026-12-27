#!/usr/bin/env python3
"""Extrai linhas datadas de um despejo de RAM, com filtro (qualquer data).

Uso: python3 tmp-ramlines2.py <ram.bin> [palavra]
"""
import re
import sys

path = sys.argv[1]
needle = sys.argv[2] if len(sys.argv) > 2 else ""
pattern = re.compile(rb"20[0-9]{2}-[0-9]{2}-[0-9]{2}T[0-9:]{8} [ -~]{0,200}")
seen = set()
lines = []
with open(path, "rb") as handle:
    while True:
        chunk = handle.read(1 << 24)
        if not chunk:
            break
        for match in pattern.finditer(chunk):
            text = match.group(0).decode("latin-1")
            if needle and needle not in text:
                continue
            if text in seen:
                continue
            seen.add(text)
            lines.append(text)
lines.sort()
for item in lines:
    print(item)
print("total: %d" % len(lines))