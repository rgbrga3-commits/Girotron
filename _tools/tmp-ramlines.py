#!/usr/bin/env python3
"""Extrai linhas datadas (2026-12-20T...) de um despejo de RAM, com filtro.

Uso: python3 tmp-ramlines.py <ram.bin> [palavra]
"""
import re
import sys

path = sys.argv[1]
needle = sys.argv[2] if len(sys.argv) > 2 else ""
pattern = re.compile(rb"2026-12-20T[0-9:]{8} [ -~]{0,220}")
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
for item in lines:
    print(item)
print("total: %d" % len(lines))