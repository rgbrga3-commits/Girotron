#!/usr/bin/env python3
"""S53b-S53d (2026-12-25): documenta o diagnostico do denied 53 (S44 sec.19,
inventario 19, CONTINUAR, .clinerules).  Idempotente."""
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
SRC = T / "tmp-s53"


def load(n):
    return (SRC / n).read_text(encoding="utf-8").replace("\r\n", "\n")


def append(path, marker, text, crlf):
    raw = path.read_bytes()
    if marker.encode() in raw:
        print("ja' tem", marker, "->", path.name)
        return
    data = raw.replace(b"\r\n", b"\n")
    if not data.endswith(b"\n"):
        data += b"\n"
    data = data + b"\n" + text.encode("utf-8")
    if crlf:
        data = data.replace(b"\n", b"\r\n")
    path.write_bytes(data)
    print("escrito", path.name, len(data))


append(ROOT / "_tools/S44-DIAGNOSTICO-REDE.md", "## 19. S53b-S53d (2026-12-25)",
       load("sec19-s44.md"), False)
append(ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md", "19. **S53b-S53d (2026-12-25)",
       load("inv19.md"), False)
append(ROOT / "CONTINUAR-PROJETO.md", "## S53b-S53d (2026-12-25)",
       load("cont-s53b.md"), True)
append(ROOT / ".clinerules", "## `denied request 53` (S53b-S53d",
       load("rules-s53b.md"), True)