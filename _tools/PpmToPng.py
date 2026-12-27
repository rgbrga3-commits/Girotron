#!/usr/bin/env python3
"""Converte capturas PPM (do monitor do QEMU) em PNG, para as poder ver.

Os testes guardam capturas em _tools/test-results/*.ppm (formato binario P6,
que nao se abre em visualizadores comuns). Este utilitario escreve o PNG ao
lado.

Uso:
    python3 PpmToPng.py captura.ppm [outra.ppm ...]
"""

import struct
import sys
import zlib
from pathlib import Path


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


def chunk(tag, payload):
    body = tag + payload
    return (struct.pack(">I", len(payload)) + body +
        struct.pack(">I", zlib.crc32(body) & 0xffffffff))


def write_png(path, width, height, rgb):
    raw = bytearray()
    for y in range(height):
        raw.append(0)
        raw += rgb[y * width * 3:(y + 1) * width * 3]
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 6))
    png += chunk(b"IEND", b"")
    Path(path).write_bytes(png)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 2
    for argument in argv[1:]:
        source = Path(argument)
        target = source.with_suffix(".png")
        width, height, rgb = read_ppm(source)
        write_png(target, width, height, rgb)
        print("{:<40} {}x{} -> {}".format(source.name, width, height,
            target.name))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
