#!/usr/bin/env python3
"""Compara o dump de coeficientes do C (/tmp/c.dump) com o de referencia
(/tmp/py.dump). Uso de ensaio, 2026-12-19."""
import sys


def load_c(path):
    out = []
    for line in open(path):
        if not line.startswith("DUMP "):
            continue
        parts = line.split()
        if len(parts) < 5:
            continue
        acs = [t for t in parts[4:] if ":" in t]
        out.append((parts[1], parts[2], parts[3], parts[4], acs))
    return out


def load_py(path):
    out = []
    for line in open(path):
        parts = line.split()
        acs = [t for t in parts[5:] if ":" in t]
        out.append((parts[0], parts[1], parts[2], parts[3], acs))
    return out


def main():
    c = load_c(sys.argv[1])
    p = load_py(sys.argv[2])
    print("linhas C", len(c), "linhas Py", len(p))
    diff = 0
    for i, (a, b) in enumerate(zip(c, p)):
        if a != b:
            diff += 1
            if diff <= 10:
                print("DIF", i, "C:", a, "PY:", b)
    print("total diferencas", diff)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
