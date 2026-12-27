#!/usr/bin/env python3
"""Recorta uma caixa de uma captura PPM e escreve o PPM + PNG do recorte.

Serve para ler texto do ecra das corridas em QEMU **sem OCR**: recorta-se a
linha que interessa (a lista do Eolita, a barra de tarefas, a pagina inicial) e
le-se a imagem.

Uso:
    python3 Crop-GiroTron-Ppm.py ENTRADA.ppm SAIDA.ppm X0 Y0 X1 Y1

Exemplo (a razao de uma unidade que nao abriu, na lista do Eolita):
    python3 Crop-GiroTron-Ppm.py _tools/test-results/final-fonte-2.ppm \\
        /tmp/lista.ppm 130 300 900 360
"""

import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent


def read_ppm(path):
    data = Path(path).read_bytes()
    fields = []
    index = 0
    while len(fields) < 4:
        while data[index:index + 1].isspace():
            index += 1
        if data[index:index + 1] == b"#":
            while data[index:index + 1] != b"\n":
                index += 1
            continue
        start = index
        while not data[index:index + 1].isspace():
            index += 1
        fields.append(data[start:index])
    index += 1
    width, height = int(fields[1]), int(fields[2])
    return width, height, data[index:index + width * height * 3]


def main(argv):
    source, target = argv[1], argv[2]
    x0, y0, x1, y1 = (int(value) for value in argv[3:7])
    width, height, pixels = read_ppm(source)
    x1 = min(x1, width)
    y1 = min(y1, height)
    with open(target, "wb") as handle:
        handle.write("P6\n{} {}\n255\n".format(x1 - x0, y1 - y0).encode())
        for y in range(y0, y1):
            handle.write(pixels[(y * width + x0) * 3:(y * width + x1) * 3])
    subprocess.run(["python3", str(TOOLS / "PpmToPng.py"), target], check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
