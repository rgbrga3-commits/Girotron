#!/usr/bin/env python3
"""S50 (2026-12-24): poe a documentacao do S50 nos quatro sitios do costume.

  _tools/S44-DIAGNOSTICO-REDE.md            sec. 15   (LF)
  INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md     item 15   (LF)
  CONTINUAR-PROJETO.md                      sec. S50  (CRLF)
  .clinerules                               regra     (CRLF)

Idempotente: se a marca "S50" ja' la' estiver nao toca.  Le os blocos de
_tools/tmp-s50/*.md (sec15-s44.md, sec15-s44b.md, sec15-s44c.md,
sec15-s44d.md, inv15.md, cont-s50.md, clinerules-s50.md).
"""
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
SRC = T / "tmp-s50"

S44 = ROOT / "_tools/S44-DIAGNOSTICO-REDE.md"
INV = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"
CONT = ROOT / "CONTINUAR-PROJETO.md"
RULES = ROOT / ".clinerules"


def load(*names):
    out = []
    for n in names:
        out.append((SRC / n).read_text(encoding="utf-8").replace("\r\n", "\n"))
    return "\n".join(out)


def lf_append(path, marker, text):
    raw = path.read_bytes()
    if marker.encode() in raw:
        print("ja' tem", marker, "->", path.name)
        return
    if b"\r\n" in raw:
        print("AVISO:", path.name, "tinha CRLF; a normalizar")
        raw = raw.replace(b"\r\n", b"\n")
    data = raw if raw.endswith(b"\n") else raw + b"\n"
    data = data + b"\n" + text.replace("\r\n", "\n").encode("utf-8")
    if not data.endswith(b"\n"):
        data += b"\n"
    path.write_bytes(data)
    print("escrito", path.name, len(data), "bytes (LF)")


def crlf_append(path, marker, text):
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
    data = data.replace(b"\r\n", b"\n").replace(b"\n", b"\r\n")
    path.write_bytes(data)
    print("escrito", path.name, len(data), "bytes (CRLF)")


def main():
    need = ["sec15-s44.md", "sec15-s44b.md", "sec15-s44c.md",
            "sec15-s44d.md", "inv15.md", "cont-s50.md", "clinerules-s50.md"]
    for n in need:
        if not (SRC / n).exists():
            print("falta", SRC / n, file=sys.stderr)
            return 1
    lf_append(S44, "## 15. S50 (2026-12-24)", load(
        "sec15-s44.md", "sec15-s44b.md", "sec15-s44c.md", "sec15-s44d.md"))
    lf_append(INV, "15. **S50 (2026-12-24)", load("inv15.md"))
    crlf_append(CONT, "## S50 (2026-12-24)", load("cont-s50.md"))
    crlf_append(RULES, "## Rede: o `stat` do `service` pode dar EINVAL",
                load("clinerules-s50.md"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
