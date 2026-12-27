#!/usr/bin/env python3
"""Conta as linhas de TEXTO claro dentro da janela de um screendump PPM.

Serve para provar, sem OCR, que uma janela (ex.: o Gestor de Processos)
desenhou varias linhas de conteudo. Procura pixels claros (texto) na faixa
central x=140..600 e agrupa-os por y.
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
        start = idx
        while data[idx:idx + 1] not in b" \t\r\n":
            idx += 1
        tokens.append(data[start:idx])
    idx += 1
    width, height = int(tokens[0]), int(tokens[1])
    return width, height, data[idx:idx + width * height * 3]


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    width, height, px = read_ppm(argv[1])
    x0, x1 = 230, 790
    y0, y1 = 50, 520
    rows = []
    for y in range(y0, min(y1, height)):
        count = 0
        for x in range(x0, min(x1, width)):
            i = (y * width + x) * 3
            r, g, b = px[i], px[i + 1], px[i + 2]
            # fundo do painel do Gestor = rgb(15,23,42); tudo o resto e' texto
            if abs(r - 15) <= 10 and abs(g - 23) <= 10 and abs(b - 42) <= 10:
                continue
            if r < 30 and g < 35 and b < 50:
                continue
            count += 1
        if count >= 3:
            rows.append(y)
    # agrupa y consecutivos em linhas de texto
    lines = []
    if rows:
        start = prev = rows[0]
        for y in rows[1:]:
            if y == prev + 1:
                prev = y
                continue
            lines.append((start, prev))
            start = prev = y
        lines.append((start, prev))
    print("{}: {} faixas de texto claro na faixa x=[{},{}]".format(
        Path(argv[1]).name, len(lines), x0, x1))
    for (a, b) in lines:
        print("   y={}..{} (altura {})".format(a, b, b - a + 1))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))