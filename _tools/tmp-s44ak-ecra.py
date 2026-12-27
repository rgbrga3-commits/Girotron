#!/usr/bin/env python3
"""S44AK: captura o ecra do QEMU (QMP screendump) e converte PPM -> PNG."""
import json
import socket
import struct
import zlib
from pathlib import Path

OUT = Path("/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools")
PPM = "/tmp/s44.ppm"
PNG = OUT / "tmp-s44ecra.png"


def qmp(cmds):
    s = socket.create_connection(("127.0.0.1", 5584), timeout=15)
    f = s.makefile("rwb")
    f.readline()  # greeting
    f.write(b'{"execute":"qmp_capabilities"}\n')
    f.flush()
    f.readline()
    res = []
    for c in cmds:
        f.write(json.dumps(c).encode() + b"\n")
        f.flush()
        res.append(f.readline())
    s.close()
    return res


def read_ppm(path):
    f = open(path, "rb")
    assert f.readline().strip() == b"P6", "nao e' PPM P6"
    line = f.readline()
    while line.startswith(b"#"):
        line = f.readline()
    w, h = map(int, line.split())
    f.readline()  # maxval
    data = f.read(w * h * 3)
    return w, h, data


def write_png(path, w, h, rgb):
    raw = b"".join(b"\x00" + rgb[y * w * 3:(y + 1) * w * 3] for y in range(h))

    def chunk(t, d):
        return (struct.pack(">I", len(d)) + t + d +
                struct.pack(">I", zlib.crc32(t + d) & 0xffffffff))

    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(raw, 6))
    png += chunk(b"IEND", b"")
    open(path, "wb").write(png)


print(qmp([{"execute": "screendump", "arguments": {"filename": PPM}}]))
w, h, rgb = read_ppm(PPM)
write_png(PNG, w, h, rgb)
print("ecra: %dx%d -> %s (%d bytes)" % (w, h, PNG, PNG.stat().st_size))
