#!/usr/bin/env python3
"""S57: recorta uma regiao do screendump PPM e grava PNG (com ampliacao).

Uso: python crop.py <in.ppm> <out.png> <x> <y> <w> <h> [escala]
Sem dependencias (zlib/struct), como o ppm2png do S50.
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
    pos += 1
    w, h, maxval = vals
    if maxval != 255:
        raise SystemExit("maxval %d nao suportado" % maxval)
    pix = data[pos:]
    return w, h, pix[:w * h * 3]


def write_png(path, w, h, rgb):
    raw = bytearray()
    for y in range(h):
        raw.append(0)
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
    if len(sys.argv) < 7:
        raise SystemExit(__doc__)
    w, h, pix = read_ppm(sys.argv[1])
    out = sys.argv[2]
    x, y, cw, ch = (int(v) for v in sys.argv[3:7])
    scale = int(sys.argv[7]) if len(sys.argv) > 7 else 3
    x = max(0, min(x, w - 1))
    y = max(0, min(y, h - 1))
    cw = max(1, min(cw, w - x))
    ch = max(1, min(ch, h - y))
    o = bytearray()
    for row in range(ch):
        line = bytearray()
        base = ((y + row) * w + x) * 3
        for col in range(cw):
            px = pix[base + col * 3:base + col * 3 + 3]
            line += px * scale
        for _ in range(scale):
            o += line
    write_png(out, cw * scale, ch * scale, bytes(o))
    print("ecra %dx%d; recorte %dx%d em (%d,%d) x%d -> %s" %
          (w, h, cw, ch, x, y, scale, out))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
