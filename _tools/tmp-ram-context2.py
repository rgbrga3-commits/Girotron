#!/usr/bin/env python3
"""Contexto cru apos cada 'service up /service/ahci' no despejo + procuras curtas."""
from pathlib import Path

p = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/ahman3-ram.bin")
data = p.read_bytes()

def clean(seg):
    return "".join(c if (c == "\n" or 32 <= ord(c) < 127) else "·" for c in seg.decode("utf-8", "replace"))

needle = b"service up /service/ahci exit=0"
start = 0
n = 0
while n < 4:
    i = data.find(needle, start)
    if i < 0:
        break
    print(f"=== ocorrencia {n} offset {i}")
    print(clean(data[i: i + 4000]))
    print("=== fim")
    start = i + len(needle)
    n += 1

for nd in [b"ahci: intr", b"ahci: timeout", b"ahci: open", b"ahci: init", b"ahci: id",
           b"pinheiro", b"GOOD_DEV", b"device connected", b"unable to identify",
           b"unsupported ATA", b"HBA v"]:
    print(nd, "ocorrencias:", data.count(nd))
