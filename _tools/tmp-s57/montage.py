#!/usr/bin/env python3
"""S57 (2026-12-25): montagem de recortes (um por linha) para a imagem de
prova das correccoes.

Uso: python montage.py <out.png> <x> <y> <w> <h> <escala> <in.ppm> [...]

Cada PPM entra como uma faixa; entre faixas fica uma linha de separacao cinza
escura.  Sem dependencias (zlib/struct), como o crop.py.
"""
import struct
import sys
import zlib
from pathlib import Path

SEP = 6
SEP_RGB = (60, 60, 60)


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
    return w, h, data[pos:pos + w * h * 3]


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


def recorte(pix, w, x, y, cw, ch, scale):
    linhas = []
    for row in range(ch):
        base = ((y + row) * w + x) * 3
        linha = bytearray()
        for col in range(cw):
            px = pix[base + col * 3:base + col * 3 + 3]
            linha += px * scale
        for _ in range(scale):
            linhas.append(bytes(linha))
    return linhas


def main():
    if len(sys.argv) < 8:
        raise SystemExit(__doc__)
    out = sys.argv[1]
    x, y, cw, ch, scale = (int(v) for v in sys.argv[2:7])
    entradas = sys.argv[7:]
    faixas = []
    larg = 0
    for arq in entradas:
        w, h, pix = read_ppm(arq)
        x0 = max(0, min(x, w - 1))
        y0 = max(0, min(y, h - 1))
        c = max(1, min(cw, w - x0))
        a = max(1, min(ch, h - y0))
        linhas = recorte(pix, w, x0, y0, c, a, scale)
        faixas.append(linhas)
        larg = max(larg, len(linhas[0]) // 3)
    total = sum(len(f) for f in faixas) + SEP * (len(faixas) - 1)
    sep = bytes(SEP_RGB) * larg
    corpo = bytearray()
    for i, faixas_linhas in enumerate(faixas):
        for linha in faixas_linhas:
            corpo += linha + bytes(3) * (larg - len(linha) // 3)
        if i + 1 < len(faixas):
            for _ in range(SEP):
                corpo += sep
    escrever = write_png(out, larg, total, bytes(corpo))
    print("montagem %dx%d com %d faixas -> %s (ret=%s)" %
          (larg, total, len(faixas), out, escrever))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
