#!/usr/bin/env python3
"""S58: acerta o sha/tamanho do etc/girotron-netinit nas notas (o ficheiro
final, com o bounded 4, tem 49 567 B sha256 0a601737...)."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
NL = "\n"

TROCAS = [
    ("_tools/S44-DIAGNOSTICO-REDE.md",
     "`etc/girotron-netinit` sha256 `075db20a...`",
     "`etc/girotron-netinit` 49 567 B sha256\n`0a601737...`"),
    ("INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md",
     "`etc/girotron-netinit`\n      `075db20a...`",
     "`etc/girotron-netinit` 49 567 B\n      `0a601737...`"),
]


def main():
    for rel, antigo, novo in TROCAS:
        p = ROOT / rel
        t = p.read_text(encoding="utf-8")
        n = t.count(antigo)
        print(rel, "ocorrencias:", n)
        if n:
            t = t.replace(antigo, novo)
            p.write_text(t, encoding="utf-8", newline=NL)
    return 0


if __name__ == "__main__":
    sys.exit(main())
