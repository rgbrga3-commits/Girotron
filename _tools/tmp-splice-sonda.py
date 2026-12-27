#!/usr/bin/env python3
# Substitui o bloco da sonda do console em girotron_desktop.c pelo bloco novo
# (so' leitura dos registos de /var/run). Uso: tmp-splice-sonda.py
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
SRC = TOOLS.parent / "minix" / "commands" / "girotron" / "girotron_desktop.c"

START = "/* ============================= Sonda GiroTron ============================="
END = "/*\n * Linhas VISUAIS do console com a largura atual da janela."

data = SRC.read_text(encoding="utf-8")
start = data.index(START)
end = data.index(END)
assert end > start
novo = "".join((TOOLS / ("tmp-sonda-p%d.txt" % n)).read_text(encoding="utf-8")
               for n in range(1, 6))
out = data[:start] + novo + "\n" + data[end:]
SRC.write_text(out, encoding="utf-8", newline="\n")
print("bloco antigo: %d bytes; bloco novo: %d bytes" % (end - start, len(novo)))
