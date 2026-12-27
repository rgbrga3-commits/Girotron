#!/usr/bin/env python3
"""S56 (2026-12-25): documenta a ronda da rede no HP (S44 sec. 22, inventario
22, CONTINUAR S56, .clinerules).  Idempotente."""
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
SRC = T / "tmp-s56"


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


append(ROOT / "_tools/S44-DIAGNOSTICO-REDE.md", "## 22. S56 (2026-12-25)",
       load("sec22-s44.md"), False)
append(ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md", "22. **S56 (2026-12-25)",
       load("inv22.md"), False)
append(ROOT / "CONTINUAR-PROJETO.md", "## S56 (2026-12-25)",
       load("cont-s56.md"), True)
append(ROOT / ".clinerules", "## Rede no HP (S56, 2026-12-25)",
       load("rules-s56.md"), True)
