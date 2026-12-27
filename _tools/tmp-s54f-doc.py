#!/usr/bin/env python3
"""S54F (2026-12-25): documenta a resolucao do denied request 53 (S44 sec.20,
inventario 20, CONTINUAR, .clinerules).  Idempotente."""
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
SRC = T / "tmp-s54"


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


append(ROOT / "_tools/S44-DIAGNOSTICO-REDE.md", "## 20. S54F (2026-12-25)",
       load("sec20-s44.md"), False)
append(ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md", "20. **S54F (2026-12-25)",
       load("inv20.md"), False)
append(ROOT / "CONTINUAR-PROJETO.md", "## S54F (2026-12-25)",
       load("cont-s54.md"), True)
append(ROOT / ".clinerules", "## `service init` no `/etc/system.conf` (S54F",
       load("rules-s54.md"), True)