#!/usr/bin/env python3
"""Converte um .ppm (P6, o formato do screendump do QEMU) em .png.

Uso: python _tools/ppm_to_png.py entrada.ppm [saida.png]

Serve para abrir as capturas passo-a-passo do runner QEMU (so converte a
imagem final para PNG); usa zlib da biblioteca padrao, sem dependencias.
"""
import struct
import sys
import zlib
from pathlib import Path


def read_ppm(path):
    data = Path(path).read_bytes()
    if not data.startswith(b"P6"):
        raise SystemExit("nao e um PPM P6: {}".format(path))
    fields = []
    index = 2
    while len(fields) < 3:
        while index < len(data) and data[index:index + 1].isspace():
            index += 1
        if data[index:index + 1] == b"#":
            while data[index:index + 1] not in (b"\n", b""):
                index += 1
            continue
        start = index
        while index < len(data) and not data[index:index + 1].isspace():
            index += 1
        fields.append(int(data[start:index]))
    index += 1
    width, height, maximum = fields
    if maximum != 255:
        raise SystemExit("PPM com maximo {} nao suportado".format(maximum))
    pixels = data[index:index + width * height * 3]
    return width, height, pixels


def write_png(path, width, height, pixels):
    raw = bytearray()
    stride = width * 3
    for row in range(height):
        raw.append(0)                       # filtro None
        raw += pixels[row * stride:(row + 1) * stride]

    def chunk(tag, payload):
        body = tag + payload
        return (struct.pack(">I", len(payload)) + body +
                struct.pack(">I", zlib.crc32(body) & 0xffffffff))

    header = struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0)
    Path(path).write_bytes(
        b"\x89PNG\r\n\x1a\n" +
        chunk(b"IHDR", header) +
        chunk(b"IDAT", zlib.compress(bytes(raw), 9)) +
        chunk(b"IEND", b""))


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    source = argv[1]
    target = argv[2] if len(argv) > 2 else str(Path(source).with_suffix(".png"))
    width, height, pixels = read_ppm(source)
    write_png(target, width, height, pixels)
    print("{} -> {} ({}x{})".format(source, target, width, height))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))