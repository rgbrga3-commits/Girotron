#!/usr/bin/env python3
"""S53 (2026-12-25): documentacao nos quatro sitios (S44 sec.18, inventario 18,
CONTINUAR S53, .clinerules).  Idempotente."""
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
SRC = T / "tmp-s53"
S44 = ROOT / "_tools/S44-DIAGNOSTICO-REDE.md"
INV = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"
CONT = ROOT / "CONTINUAR-PROJETO.md"
RULES = ROOT / ".clinerules"


def load(*names):
    return "\n".join((SRC / n).read_text(encoding="utf-8").replace("\r\n", "\n") for n in names)


def append(path, marker, text, crlf):
    raw = path.read_bytes()
    if marker.encode() in raw:
        print("ja' tem", marker, "->", path.name)
        return
    data = raw.replace(b"\r\n", b"\n")
    if not data.endswith(b"\n"):
        data += b"\n"
    data = data + b"\n" + text.replace("\r\n", "\n").encode("utf-8")
    if not data.endswith(b"\n"):
        data += b"\n"
    if crlf:
        data = data.replace(b"\n", b"\r\n")
    path.write_bytes(data)
    print("escrito", path.name, len(data), "bytes", "CRLF" if crlf else "LF")


append(S44, "## 18. S53 (2026-12-25)", load("sec18-s44.md"), False)
append(INV, "18. **S53 (2026-12-25)", load("inv18.md"), False)
append(CONT, "## S53 (2026-12-25)", load("cont-s53.md"), True)
append(RULES, "## Nao tentar construir o kernel", load("rules-s53.md"), True)