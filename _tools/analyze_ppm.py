#!/usr/bin/env python3
"""Estatisticas de um screendump PPM (P6) do QEMU: prova que a interface
desenhou (quadro nao-preto), sem precisar de PIL."""
import sys
from pathlib import Path


def main():
    path = Path(sys.argv[1] if len(sys.argv) > 1 else "/tmp/llama2-screen.ppm")
    if not path.exists():
        print("sem ficheiro: {}".format(path))
        return 2
    data = path.read_bytes()
    if not data.startswith(b"P6"):
        print("nao e' um PPM P6: {}".format(path))
        return 2
    idx = [2]

    def token():
        while data[idx[0]] in b" \t\r\n":
            idx[0] += 1
        start = idx[0]
        while data[idx[0]] not in b" \t\r\n":
            idx[0] += 1
        return data[start:idx[0]]

    width = int(token())
    height = int(token())
    maxval = int(token())
    idx[0] += 1
    pixels = data[idx[0]:idx[0] + width * height * 3]
    total = width * height
    step = max(1, total // 300000)
    sampled = nonblack = 0
    colors = set()
    for i in range(0, total, step):
        r = pixels[i * 3]
        g = pixels[i * 3 + 1]
        b = pixels[i * 3 + 2]
        if r or g or b:
            nonblack += 1
        colors.add((r >> 4, g >> 4, b >> 4))
        sampled += 1
    pct = 100.0 * nonblack / sampled if sampled else 0.0
    print("ppm {}x{} max={}".format(width, height, maxval))
    print("pixels amostrados: {}".format(sampled))
    print("nao-preto: {}/{} = {:.1f}%".format(nonblack, sampled, pct))
    print("cores (4-bit por canal): {}".format(len(colors)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
