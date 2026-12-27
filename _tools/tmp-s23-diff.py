#!/usr/bin/env python3
"""Caixa da diferenca entre duas capturas PPM (S23).

Uso: python3 tmp-s23-diff.py <a.ppm> <b.ppm> [topo_ignorado]
"""
import sys
from pathlib import Path


def load_ppm(path):
    data = Path(path).read_bytes()
    i = 3
    fields = []
    while len(fields) < 3:
        while data[i:i + 1].isspace():
            i += 1
        start = i
        while not data[i:i + 1].isspace():
            i += 1
        fields.append(int(data[start:i]))
    i += 1
    w, h, _ = fields
    return w, h, data[i:i + w * h * 3]


def main():
    w1, h1, pa = load_ppm(sys.argv[1])
    w2, h2, pb = load_ppm(sys.argv[2])
    top = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    if (w1, h1) != (w2, h2):
        print("tamanhos diferentes")
        return 1
    xs = []
    ys = []
    row_bytes = w1 * 3
    for y in range(top, h1):
        base = y * row_bytes
        if pa[base:base + row_bytes] == pb[base:base + row_bytes]:
            continue
        for x in range(w1):
            o = base + x * 3
            if pa[o:o + 3] != pb[o:o + 3]:
                xs.append(x)
                ys.append(y)
    if not xs:
        print("sem diferenca")
        return 0
    print("caixa: x %d..%d  y %d..%d  (%d pixeis)" %
        (min(xs), max(xs), min(ys), max(ys), len(xs)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
