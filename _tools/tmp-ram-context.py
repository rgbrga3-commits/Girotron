#!/usr/bin/env python3
"""Procura contexto no despejo de RAM (bytes) em torno de agulhas do log do servico."""
import sys
from pathlib import Path

p = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/ahman3-ram.bin")
data = p.read_bytes()
print("tamanho:", len(data))

def ctx(needle, before=600, after=2500, limit=3):
    print(f"=== agulha {needle!r}")
    start = 0
    n = 0
    while n < limit:
        i = data.find(needle, start)
        if i < 0:
            break
        print(f"-- offset {i}")
        seg = data[max(0, i - before): i + after]
        txt = seg.decode("utf-8", "replace")
        txt = "".join(c if (c == "\n" or 32 <= ord(c) < 127 or ord(c) > 127) else "·" for c in txt)
        print(txt)
        print("-- fim contexto")
        start = i + len(needle)
        n += 1
    if n == 0:
        print("(sem ocorrencias)")

ctx(b"service up /service/ahci")
ctx(b"ahci: init")
ctx(b"init bar")
