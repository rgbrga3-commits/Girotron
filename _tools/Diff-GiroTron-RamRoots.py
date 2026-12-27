#!/usr/bin/env python3
"""Compara dois ficheiros RAM-root (.mfs) do GiroTron.

Serve para responder a perguntas do tipo "o que e que a imagem X tem que a
imagem Y nao tem" (servicos, configs, binarios) sem abrir as imagens: extrai-se
a RAM-root com `Extract-GiroTron-RamRoot.py` e compara-se aqui.

Uso:
    python3 Diff-GiroTron-RamRoots.py <a.mfs> <b.mfs> [filtro]

Saida:
  * entradas so em A e so em B (pastas/ficheiros)
  * entradas comuns com tamanho diferente (as maiores diferencas primeiro)
O filtro opcional e uma regex aplicada ao caminho.
"""

import re
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
LIST = TOOLS / "List-GiroTron-RamRoot.py"
ENTRY = re.compile(r"^([d-])\s+(\d+)\s+ino=(\d+)\s+(\S.*)$")


def listing(path):
    out = subprocess.run([sys.executable, str(LIST), str(path)],
        capture_output=True, text=True, check=False).stdout
    entries = {}
    for line in out.splitlines():
        match = ENTRY.match(line.strip())
        if match:
            entries[match.group(4)] = int(match.group(2))
    return entries


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    pattern = re.compile(argv[3]) if len(argv) > 3 else None
    a = listing(argv[1])
    b = listing(argv[2])
    only_a = sorted(p for p in a if p not in b and
        (pattern is None or pattern.search(p)))
    only_b = sorted(p for p in b if p not in a and
        (pattern is None or pattern.search(p)))
    print("=== so em {}: {} ===".format(argv[1], len(only_a)))
    for path in only_a[:60]:
        print("  {:>9}  {}".format(a[path], path))
    print("=== so em {}: {} ===".format(argv[2], len(only_b)))
    for path in only_b[:60]:
        print("  {:>9}  {}".format(b[path], path))
    diffs = [(abs(a[p] - b[p]), p, a[p], b[p]) for p in a
        if p in b and a[p] != b[p] and (pattern is None or pattern.search(p))]
    diffs.sort(reverse=True)
    print("=== tamanho diferente: {} ===".format(len(diffs)))
    for _, path, size_a, size_b in diffs[:60]:
        print("  {:>9} -> {:>9}  {}".format(size_a, size_b, path))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))