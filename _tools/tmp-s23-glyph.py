#!/usr/bin/env python3
"""Procura o glifo do ponteiro numa captura PPM do convidado (S23).

O rato do desktop desenha uma seta preta com contorno branco. O script
procura essa assinatura (bloco de pixeis pretos em escada) na area do ecra
abaixo da barra de topo e imprime o canto superior esquerdo (a ponta).

Uso:
    python3 tmp-s23-glyph.py <captura.ppm> [mostrar]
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


def pixel(data, w, x, y):
    o = (y * w + x) * 3
    return data[o], data[o + 1], data[o + 2]


def is_black(data, w, x, y):
    r, g, b = pixel(data, w, x, y)
    return r < 40 and g < 40 and b < 40


def main():
    w, h, data = load_ppm(sys.argv[1])
    show = len(sys.argv) > 2
    # A seta tem, na ponta, uma coluna de 1 px preto, depois 2, 3 ... e uma
    # haste vertical comprida (>= 8 px) na coluna x+1.
    for y in range(40, h - 14):
        for x in range(0, w - 14):
            if not is_black(data, w, x, y):
                continue
            run = 0
            while run < 12 and is_black(data, w, x + 1, y + run):
                run += 1
            if run < 8:
                continue
            # a coluna x+2 tambem preta em baixo (corpo da seta)
            body = 0
            while body < 12 and is_black(data, w, x + 2, y + 1 + body):
                body += 1
            if body < 5:
                continue
            print("ponta em (%d,%d) haste=%d corpo=%d" % (x, y, run, body))
            if show:
                for yy in range(y - 1, y + 14):
                    line = ""
                    for xx in range(x - 1, x + 14):
                        r, g, b = pixel(data, w, xx, yy)
                        if (r, g, b) == (0, 0, 0):
                            line += "#"
                        elif r > 240 and g > 240 and b > 240:
                            line += "."
                        else:
                            line += "+"
                    print(line)
            return 0
    print("ponteiro nao encontrado")
    return 1


if __name__ == "__main__":
    raise SystemExit(main())
