#!/usr/bin/env python3
"""grep util: python _tools/tmp-grep.py <ficheiro> <padrao> [<padrao> ...]

Uso: procura por regex, mostra "<linha>: <texto>" e o total de cada padrao.
Evita o bash do WSL (os scripts com CRLF rebentam) e o Select-String do
PowerShell (quebra as linhas todas no terminal).
"""
import re
import sys
from pathlib import Path


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    path = Path(argv[1])
    if not path.is_absolute():
        path = Path.cwd() / path
    lines = path.read_text(encoding="utf-8", errors="replace").splitlines()
    for pattern in argv[2:]:
        rx = re.compile(pattern)
        hits = [(n, line) for n, line in enumerate(lines, 1) if rx.search(line)]
        print("===== {} -> {} ocorrencias =====".format(pattern, len(hits)))
        for n, line in hits[:int(__import__("os").environ.get("GREP_MAX", "60"))]:
            print("{:5d}: {}".format(n, line.strip()[:160]))
        if len(hits) > 60:
            print("      ... ({} mais)".format(len(hits) - 60))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
