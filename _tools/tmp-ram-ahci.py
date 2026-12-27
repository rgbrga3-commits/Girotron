#!/usr/bin/env python3
"""Extrai do despejo de RAM as linhas do driver ahci e do rc (veredito HDC)."""
import re, sys
from pathlib import Path

p = Path(sys.argv[1] if len(sys.argv) > 1 else
         "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/ahman3-ram.bin")
data = p.read_bytes()

def show(title, pat, limit=120):
    seen = []
    for m in pat.finditer(data):
        s = m.group(0)
        try:
            txt = s.decode("utf-8", "replace").strip()
        except Exception:
            continue
        if txt and txt not in seen:
            seen.append(txt)
    print(f"=== {title}: {len(seen)} distintas")
    for t in seen[:limit]:
        print(" ", t)

show("AHCI trace (fd2)",
     re.compile(rb"ahci: (init|porta|intr|timeout|devcheck|connect|identify|id|open)[^\x00\n]{0,100}"))
show("RC veredito escrito (timestamp)",
     re.compile(rb"2026-12-12T22:[^\x00\n]{0,120}"))
show("AHCI mensagens varias",
     re.compile(rb"ahci:[^\x00\n]{0,120}"), 60)
