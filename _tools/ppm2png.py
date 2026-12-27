#!/usr/bin/env python3
"""Converte um screendump PPM (P6) do QEMU para PNG usando apenas a stdlib."""
import struct
import sys
import zlib
from pathlib import Path


def read_token(data, index):
    while data[index] in b" \t\r\n":
        index += 1
    end = index
    while data[end] not in b" \t\r\n":
        end += 1
    return data[index:end], end


def main():
    src = Path(sys.argv[1])
    dst = Path(sys.argv[2])
    data = src.read_bytes()
    if not data.startswith(b"P6"):
        raise SystemExit("nao e' um PPM P6: {}".format(src))
    index = 2
    token, index = read_token(data, index)
    width = int(token)
    token, index = read_token(data, index)
    height = int(token)
    read_token(data, index)          # maxval
    index += 1                        # separador
    raw = data[index:index + width * height * 3]

    scanlines = bytearray()
    for y in range(height):
        scanlines.append(0)           # filtro PNG 0 (None)
        scanlines += raw[y * width * 3:(y + 1) * width * 3]

    def chunk(tag, payload):
        block = struct.pack(">I", len(payload)) + tag + payload
        crc = zlib.crc32(tag + payload) & 0xffffffff
        return block + struct.pack(">I", crc)

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", width, height, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(scanlines), 6))
    png += chunk(b"IEND", b"")
    dst.write_bytes(png)
    print("png {} {}x{}".format(dst, width, height))


if __name__ == "__main__":
    main()
