#!/usr/bin/env python3
"""Mostra em ASCII uma regiao de uma captura PPM (S23).

Uso: python3 tmp-s23-dump.py <captura.ppm> <x> <y> [largura] [altura]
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
    w, h, data = load_ppm(sys.argv[1])
    x0 = int(sys.argv[2])
    y0 = int(sys.argv[3])
    width = int(sys.argv[4]) if len(sys.argv) > 4 else 16
    height = int(sys.argv[5]) if len(sys.argv) > 5 else 16
    for y in range(y0, min(y0 + height, h)):
        line = ""
        for x in range(x0, min(x0 + width, w)):
            o = (y * w + x) * 3
            r, g, b = data[o], data[o + 1], data[o + 2]
            if r < 40 and g < 40 and b < 40:
                line += "#"
            elif r > 240 and g > 240 and b > 240:
                line += "."
            elif r > 200 and g > 200 and b > 200:
                line += ","
            else:
                line += "+"
        print("%3d %s" % (y, line))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
