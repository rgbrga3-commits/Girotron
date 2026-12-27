#!/usr/bin/env python3
"""S51/S52 (2026-12-25): poe a documentacao nos quatro sitios do costume.

  _tools/S44-DIAGNOSTICO-REDE.md            sec. 16 + 17   (LF)
  INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md     itens 16 + 17  (LF)
  CONTINUAR-PROJETO.md                      sec. S51       (CRLF)
  .clinerules                               regras         (CRLF)

Idempotente: se a marca ja' la' estiver nao toca.
"""
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
SRC = T / "tmp-s51"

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
    need = ["sec16-s44.md", "sec17-s44.md", "inv16.md", "cont-s51.md",
            "rules-s51.md"]
    for n in need:
        if not (SRC / n).exists():
            print("falta", SRC / n, file=sys.stderr)
            return 1
    lf_append(S44, "## 16. S51 (2026-12-25)", load("sec16-s44.md", "sec17-s44.md"))
    lf_append(INV, "16. **S51 (2026-12-25)", load("inv16.md"))
    crlf_append(CONT, "## S51 (2026-12-25)", load("cont-s51.md"))
    crlf_append(RULES, "## `devmand`: nao e' um `service`", load("rules-s51.md"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
