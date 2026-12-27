#!/usr/bin/env python3
"""S55 (2026-12-25): documenta (so' documentacao, nada de codigo) a sequencia
que inicia a interface no HP e o responsavel pela lentidao/instabilidade do
teclado e rato: o filho da sonda de volumes do desktop.
Anexa a S44 sec. 21, o inventario 21, o CONTINUAR e o .clinerules.  Idempotente."""
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
SRC = T / "tmp-s55"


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


append(ROOT / "_tools/S44-DIAGNOSTICO-REDE.md", "## 21. S55 (2026-12-25)",
       load("sec21-s44.md"), False)
append(ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md", "21. **S55 (2026-12-25)",
       load("inv21.md"), False)
append(ROOT / "CONTINUAR-PROJETO.md", "## S55 (2026-12-25)",
       load("cont-s55.md"), True)
append(ROOT / ".clinerules", "## Sonda de volumes do desktop (S55",
       load("rules-s55.md"), True)
