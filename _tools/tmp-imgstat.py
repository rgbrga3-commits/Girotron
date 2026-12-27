#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""tmp-imgstat.py -- cores dominantes de um ou mais PPM.

Serve de prova rapida de "ecra preto" (uma unica cor, ~100%) ou de "interface
desenhada" (varias cores: fundo, barra, janela, texto).

Uso: python3 tmp-imgstat.py test-results/shot1-desktop.ppm [mais...]
"""
import sys
from collections import Counter


def load(path):
    data = open(path, "rb").read()
    toks = []
    pos = 0
    while len(toks) < 4:
        if data[pos:pos + 1].isspace():
            pos += 1
            continue
        if data[pos:pos + 1] == b"#":
            while data[pos:pos + 1] != b"\n":
                pos += 1
            continue
        start = pos
        while not data[pos:pos + 1].isspace():
            pos += 1
        toks.append(data[start:pos])
    pos += 1
    width, height = int(toks[1]), int(toks[2])
    return width, height, data[pos:pos + width * height * 3]


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    for path in argv[1:]:
        width, height, px = load(path)
        counts = Counter()
        for i in range(0, len(px) - 2, 3):
            counts[(px[i], px[i + 1], px[i + 2])] += 1
        total = width * height
        print("== %s %dx%d  (%d cores distintas)" % (path, width, height,
                                                     len(counts)))
        for color, count in counts.most_common(5):
            print("   rgb%-18s %8d  %5.1f%%" % (str(color), count,
                                                100.0 * count / total))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
