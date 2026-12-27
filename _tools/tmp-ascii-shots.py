#!/usr/bin/env python3
"""Vista ASCII de um screendump PPM (sem PIL), para "ver" o layout no texto.

Cada celula da grelha mostra a cor dominante do bloco:
  '.' fundo claro do desktop   ' ' preto/escuro   '#' painel escuro
  'T' texto claro              'B' azul           'G' verde
  'R' vermelho/laranja         'Y' amarelo        'W' branco
  '?' outra cor
"""
import sys
from pathlib import Path


def read_ppm(path):
    data = Path(path).read_bytes()
    idx = 2
    tokens = []
    while len(tokens) < 3:
        while data[idx:idx + 1] in b" \t\r\n":
            idx += 1
        if data[idx:idx + 1] == b"#":
            while data[idx:idx + 1] != b"\n":
                idx += 1
            continue
        start = idx
        while data[idx:idx + 1] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx])
    idx += 1
    width, height = int(tokens[0]), int(tokens[1])
    return width, height, data[idx:idx + width * height * 3]


def classify(r, g, b):
    if r < 20 and g < 25 and b < 35:
        return ' '
    if abs(r - 219) < 30 and abs(g - 234) < 30 and abs(b - 254) < 30:
        return '.'
    if abs(r - 15) < 20 and abs(g - 23) < 20 and abs(b - 42) < 20:
        return '#'
    if abs(r - 17) < 12 and abs(g - 17) < 12 and abs(b - 17) < 12:
        return '#'
    if r > 200 and g > 200 and b > 200:
        return 'W'
    if r > 150 and g > 150 and b > 150:
        return 'T'
    if b > r + 40 and b > g + 20:
        return 'B'
    if g > r + 40 and g > b + 20:
        return 'G'
    if r > g + 40 and r > b + 40:
        return 'R'
    if r > 150 and g > 120 and b < 100:
        return 'Y'
    return '?'


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    width, height, px = read_ppm(argv[1])
    cols, rows = 64, 24
    if len(argv) >= 6:
        x0, y0, x1, y1 = (int(argv[2]), int(argv[3]), int(argv[4]),
                          int(argv[5]))
    else:
        x0, y0, x1, y1 = 0, 0, width, height
    cw, ch = (x1 - x0) // cols, (y1 - y0) // rows
    print("== {} ({}x{}), area {},{}-{},{} ==".format(
        Path(argv[1]).name, width, height, x0, y0, x1, y1))
    for ry in range(rows):
        line = []
        for cx in range(cols):
            counts = {}
            for y in range(y0 + ry * ch, y0 + (ry + 1) * ch, 3):
                for x in range(x0 + cx * cw, x0 + (cx + 1) * cw, 3):
                    i = (y * width + x) * 3
                    c = classify(px[i], px[i + 1], px[i + 2])
                    counts[c] = counts.get(c, 0) + 1
            line.append(max(counts, key=counts.get))
        print(''.join(line))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))