#!/usr/bin/env python3
"""
Compara, para cada ensaio guardado em _tools/test-results, a PRIMEIRA e a ULTIMA
captura do ecra inteiro (`<prefixo>-p3-*.ppm`). Se forem iguais, o ecra nunca
mudou depois da captura inicial -- sinal de interface parada (o relogio da barra
de tarefas e' a prova: tem de mudar de segundo em segundo).

Uso:
    python3 Check-GiroTron-Capture-Changes.py [prefixo ...]

Sem argumentos percorre os prefixos conhecidos. Saida: uma linha por ensaio.
"""

import glob
import hashlib
import os
import sys

RESULTS = os.path.join(os.path.dirname(os.path.abspath(__file__)), "test-results")
DEFAULT_PREFIXES = [
    "fatu", "dev2", "dev3", "dev5", "dev6", "dev7", "dev8", "dev9", "devA",
    "base1", "hd", "lista", "eolita",
]


def digest(path):
    with open(path, "rb") as handle:
        return hashlib.md5(handle.read()).hexdigest()[:8]


def main(prefixes):
    for prefix in prefixes:
        shots = sorted(glob.glob(os.path.join(RESULTS, prefix + "-p3-*.ppm")),
            key=os.path.getmtime)
        if len(shots) < 2:
            print("%-7s capturas=%d (sem par para comparar)" % (prefix, len(shots)))
            continue
        first, last = digest(shots[0]), digest(shots[-1])
        verdict = "IGUAIS (ecra parado)" if first == last else "diferentes (muda)"
        print("%-7s capturas=%d  %s -> %s  %s" % (prefix, len(shots), first,
            last, verdict))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:] or DEFAULT_PREFIXES))
