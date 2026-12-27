#!/usr/bin/env python3
"""Compara screendumps PPM do GiroTron sem PIL.

- Conta pixels diferentes entre a referencia (desktop) e a captura.
- Conta cores-chave das janelas (fundo do Gestor de Processos, fundo do
  Shell, cabecalhos) para provar que a janela certa abriu.
"""
import sys
from pathlib import Path


def read_ppm(path):
    data = Path(path).read_bytes()
    if not data.startswith(b"P6"):
        raise SystemExit("nao e' PPM P6: {}".format(path))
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


def main(argv):
    if len(argv) < 3:
        print(__doc__)
        return 2
    width, height, ref = read_ppm(argv[1])
    total = width * height
    keys = [
        ("fundo Gestor (15,23,42)", (15, 23, 42)),
        ("fundo Shell (17,17,17)", (17, 17, 17)),
        ("cabecalho Shell (8,145,178)", (8, 145, 178)),
        ("cabecalho Procs (180,83,9)", (180, 83, 9)),
        ("barra titulo (15,23,42)", (15, 23, 42)),
        ("texto claro (226,232,240)", (226, 232, 240)),
        ("verde (154,205,50)", (154, 205, 50)),
    ]
    for path in argv[2:]:
        _, _, cur = read_ppm(path)
        diff = 0
        counts = {name: 0 for name, _ in keys}
        for i in range(0, total * 3, 3):
            pix = cur[i:i + 3]
            if pix != ref[i:i + 3]:
                diff += 1
            for name, color in keys:
                if pix[0] == color[0] and pix[1] == color[1] and \
                        pix[2] == color[2]:
                    counts[name] += 1
        print("== {} ({}x{})".format(Path(path).name, width, height))
        print("   pixels diferentes do desktop: {} ({:.1f}%)".format(
            diff, 100.0 * diff / total))
        for name, _ in keys:
            if counts[name]:
                print("   {}: {} px".format(name, counts[name]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))