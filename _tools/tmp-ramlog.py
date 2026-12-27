#!/usr/bin/env python3
"""Extrai as linhas de registo datadas de um despejo de RAM (uma passagem).

Uso: tmp-ramlog.py /tmp/ram.bin /tmp/logx.txt
"""
import re
import sys

src, dst = sys.argv[1], sys.argv[2]
pat = re.compile(rb"2026-12-19T01:2[0-9]:[0-9][0-9][ -~]{0,220}")
seen = set()
lines = []
with open(src, "rb") as handle:
    while True:
        chunk = handle.read(1 << 24)
        if not chunk:
            break
        for m in pat.finditer(chunk):
            text = m.group(0).decode("latin-1")
            text = text.split("\n")[0][:200]
            if text not in seen:
                seen.add(text)
                lines.append(text)
with open(dst, "w", encoding="latin-1") as out:
    for item in lines:
        out.write(item + "\n")
print("linhas: %d" % len(lines))
