#!/usr/bin/env python3
"""Le a cor (RGB) de pontos de uma captura PPM (S30).

Uso: python3 tmp-s30-pixel.py <captura.ppm> <x> <y> [x y ...]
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
    coords = sys.argv[2:]
    for index in range(0, len(coords) - 1, 2):
        x = int(coords[index])
        y = int(coords[index + 1])
        o = (y * w + x) * 3
        print("(%d,%d) = %d,%d,%d" % (x, y, data[o], data[o + 1],
                                      data[o + 2]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())