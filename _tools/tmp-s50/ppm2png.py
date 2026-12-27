#!/usr/bin/env python3
"""S50: converte o shot.ppm (screendump do monitor do QEMU) em PNG.

Sem dependencias (so' zlib/struct): P6 8-bit RGB -> PNG RGB de 8 bits.
Uso: python ppm2png.py <shot.ppm> <shot.png>
"""
import struct
import sys
import zlib
from pathlib import Path


def read_ppm(path):
    data = Path(path).read_bytes()
    if not data.startswith(b"P6"):
        raise SystemExit("nao e' um PPM P6: %s" % path)
    pos = 2
    vals = []
    while len(vals) < 3:
        while pos < len(data) and data[pos:pos + 1].isspace():
            pos += 1
        if data[pos:pos + 1] == b"#":
            while data[pos:pos + 1] not in (b"\n", b""):
                pos += 1
            continue
        start = pos
        while pos < len(data) and not data[pos:pos + 1].isspace():
            pos += 1
        vals.append(int(data[start:pos]))
    pos += 1  # um unico espaco depois do maxval
    w, h, maxval = vals
    if maxval != 255:
        raise SystemExit("maxval %d nao suportado" % maxval)
    pix = data[pos:]
    if len(pix) < w * h * 3:
        raise SystemExit("truncado: %d < %d" % (len(pix), w * h * 3))
    return w, h, pix[:w * h * 3]


def write_png(path, w, h, rgb):
    raw = bytearray()
    for y in range(h):
        raw.append(0)  # filtro 0
        raw += rgb[y * w * 3:(y + 1) * w * 3]

    def chunk(tag, payload):
        return (struct.pack(">I", len(payload)) + tag + payload +
                struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF))

    out = b"\x89PNG\r\n\x1a\n"
    out += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    out += chunk(b"IDAT", zlib.compress(bytes(raw), 6))
    out += chunk(b"IEND", b"")
    Path(path).write_bytes(out)


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    w, h, rgb = read_ppm(sys.argv[1])
    write_png(sys.argv[2], w, h, rgb)
    print("%dx%d -> %s (%d bytes)" % (w, h, sys.argv[2],
                                       Path(sys.argv[2]).stat().st_size))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
