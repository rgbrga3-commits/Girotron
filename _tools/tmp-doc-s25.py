#!/usr/bin/env python3
"""Acrescenta a linha do ensaio S25 (imagem final) ao inventario."""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
DOC = ROOT / "INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md"

LINE = """* Ensaio S25 (imagem FINAL `3c9f44e6...`, arranque novo):
  `test-results/s25-1.png` -- interface completa, relogio a avancar
  (17:00:41) e SOM/icone de reiniciar-desligar em caixas separadas.
"""


def main():
    text = DOC.read_text(encoding="utf-8")
    if "Ensaio S25" in text:
        print("ja' existe")
        return 0
    marker = "* `_tools/tmp-verify-loop.sh` -> binario da imagem = destdir;"
    if marker not in text:
        print("marcador nao encontrado")
        return 1
    text = text.replace(marker, LINE + marker, 1)
    DOC.write_text(text, encoding="utf-8", newline="\n")
    print("S25 acrescentado")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())