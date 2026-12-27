#!/usr/bin/env python3
"""Remove o BOM (EF BB BF) do inicio de um ficheiro de texto (o PowerShell 5
poe-no com Set-Content -Encoding UTF8)."""
import sys
from pathlib import Path

for name in sys.argv[1:]:
    path = Path(name)
    data = path.read_bytes()
    if data.startswith(b"\xef\xbb\xbf"):
        path.write_bytes(data[3:])
        print("BOM removido:", name)
    else:
        print("sem BOM:", name)