#!/usr/bin/env python3
"""Confirma que o relogio da barra de tarefas e desenhado e que anda.

O Eolita desenha a barra do topo com o relogio em (14,10) -- o lugar do antigo
titulo "GIROTRON". Nao ha OCR aqui: o script le duas capturas PPM da mesma
corrida em QEMU (por exemplo os `.step01.ppm` e `.step02.ppm` que o
Run-GiroTron-QEMU-Image.py escreve com --shots), recorta a barra, desenha os
pixels claros em ASCII (o texto e claro sobre fundo escuro) e conta os pixels
que mudaram entre as duas. Se os digitos aparecem e a contagem e maior que
zero, o relogio desenha e avanca.

Uso:
    python _tools/Check-GiroTron-Taskbar-Clock.py CAPTURA1.ppm CAPTURA2.ppm
"""

import sys
from pathlib import Path

# Recorte da barra de tarefas: cobre o relogio inteiro ("23-11-2026 23:41:02"
# ocupa 19 caracteres x 6 px = 114 px a partir de x=14) com folga.
CROP_X0, CROP_X1 = 10, 190
CROP_Y0, CROP_Y1 = 6, 22
# Fundo da barra rgb(15,23,42) e texto rgb(226,232,240): 120 e um corte seguro.
BRIGHT = 120


def read_ppm(path):
    """Le um PPM P6 (binario) e devolve (largura, altura, bytes RGB)."""
    data = Path(path).read_bytes()
    fields = []
    index = 0
    while len(fields) < 4:
        while index < len(data) and data[index : index + 1].isspace():
            index += 1
        if data[index : index + 1] == b"#":
            while index < len(data) and data[index] != 0x0A:
                index += 1
            continue
        start = index
        while index < len(data) and not data[index : index + 1].isspace():
            index += 1
        fields.append(data[start:index])
    if fields[0] != b"P6":
        raise ValueError("{0}: nao e um PPM P6".format(path))
    width = int(fields[1])
    height = int(fields[2])
    index += 1  # o unico espaco depois do valor maximo
    pixels = data[index : index + width * height * 3]
    if len(pixels) != width * height * 3:
        raise ValueError("{0}: dados truncados".format(path))
    return width, height, pixels


def crop_brightness(width, pixels, x0, x1, y0, y1):
    """Matriz de claridade (0-255) do recorte pedido."""
    rows = []
    for y in range(y0, y1):
        row = []
        for x in range(x0, min(x1, width)):
            offset = (y * width + x) * 3
            red, green, blue = pixels[offset : offset + 3]
            row.append(max(red, green, blue))
        rows.append(row)
    return rows


def render(rows, label):
    print("{0}:".format(label))
    for row in rows:
        print("  " + "".join("#" if value >= BRIGHT else "." for value in row))


def lit_pixels(rows):
    return sum(1 for row in rows for value in row if value >= BRIGHT)


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2
    first_width, _, first_pixels = read_ppm(argv[1])
    second_width, _, second_pixels = read_ppm(argv[2])
    if first_width != second_width:
        print("capturas com larguras diferentes: {0} != {1}".format(
            first_width, second_width))
        return 2

    first = crop_brightness(first_width, first_pixels, CROP_X0, CROP_X1,
                            CROP_Y0, CROP_Y1)
    second = crop_brightness(second_width, second_pixels, CROP_X0, CROP_X1,
                             CROP_Y0, CROP_Y1)
    render(first, "captura 1 (barra de tarefas)")
    render(second, "captura 2 (barra de tarefas)")

    differing = 0
    for row_first, row_second in zip(first, second):
        for value_first, value_second in zip(row_first, row_second):
            if (value_first >= BRIGHT) != (value_second >= BRIGHT):
                differing += 1

    first_lit = lit_pixels(first)
    second_lit = lit_pixels(second)
    print("pixels claros (texto): {0} / {1}".format(first_lit, second_lit))
    print("pixels que mudaram entre as capturas: {0}".format(differing))
    if first_lit == 0 and second_lit == 0:
        print("FALHOU: a barra de tarefas nao tem texto nenhum")
        return 1
    if differing == 0:
        print("FALHOU: o relogio nao mudou entre as duas capturas")
        return 1
    print("OK: relogio desenhado na barra de tarefas e a avancar")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
