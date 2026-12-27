#!/usr/bin/env python3
# -*- coding: utf-8 -*-
"""tmp-redlines.py -- em que linhas do ecra ha texto VERMELHO?

Le um .ppm (P6) e procura pixeis avermelhados (r alto, g/b baixos) dentro da
janela inicial; agrupa-os por linha (y) para dizer exactamente que linhas da
pagina inicial estao a vermelho. E a prova empirica do que o utilizador ve.

Uso: python3 tmp-redlines.py test-results/desktop-final.ppm [x0 y0 w h]
"""
import sys


def load_ppm(path):
    """Le um P6 e devolve (width, height, bytes) saltando comentarios."""
    with open(path, "rb") as f:
        data = f.read()
    tokens = []
    pos = 0
    length = len(data)
    while len(tokens) < 4 and pos < length:
        byte = data[pos:pos + 1]
        if byte.isspace():
            pos += 1
            continue
        if byte == b"#":
            while pos < length and data[pos:pos + 1] != b"\n":
                pos += 1
            continue
        start = pos
        while pos < length and not data[pos:pos + 1].isspace():
            pos += 1
        tokens.append(data[start:pos])
    if tokens[0] != b"P6":
        raise SystemExit("nao e um PPM P6: %r" % tokens[0])
    width = int(tokens[1])
    height = int(tokens[2])
    pos += 1                       # o unico separador apos o maxval
    return width, height, data[pos:]


def main():
    path = sys.argv[1]
    width, height, pix = load_ppm(path)
    x0, y0 = 0, 0
    x1, y1 = width, height
    if len(sys.argv) >= 6:
        x0, y0 = int(sys.argv[2]), int(sys.argv[3])
        x1 = x0 + int(sys.argv[4])
        y1 = y0 + int(sys.argv[5])
    print("== %s %dx%d  (area %d,%d-%d,%d) ==" % (path, width, height, x0, y0, x1, y1))
    rows = {}
    for y in range(y0, min(y1, height)):
        base = y * width * 3
        for x in range(x0, min(x1, width)):
            r = pix[base + x * 3]
            g = pix[base + x * 3 + 1]
            b = pix[base + x * 3 + 2]
            if r >= 140 and g <= 90 and b <= 90:
                rows.setdefault(y, []).append((x, r, g, b))
    if not rows:
        print("nenhum pixel vermelho na area")
        return
    ys = sorted(rows)
    band_start = None
    prev = None
    bands = []
    for y in ys:
        if prev is None or y - prev > 2:
            if prev is not None:
                bands.append((band_start, prev))
            band_start = y
        prev = y
    bands.append((band_start, prev))
    for start, end in bands:
        count = sum(len(rows[y]) for y in range(start, end + 1))
        sample = rows[start][0]
        print("y=%3d..%-3d  %5d px vermelhos  amostra rgb(%d,%d,%d) x=%d" %
              (start, end, count, sample[1], sample[2], sample[3], sample[0]))


if __name__ == "__main__":
    main()
