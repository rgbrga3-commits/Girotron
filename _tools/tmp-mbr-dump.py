#!/usr/bin/env python3
"""Mostra o MBR (LBA 0) e o LBA 1 de uma imagem GiroTron."""
import struct
import sys
from pathlib import Path

path = Path(sys.argv[1])
with path.open("rb") as disk:
    head = disk.read(1024)
print("assinatura:", head[510:512].hex())
for index in range(4):
    entry = head[446 + index * 16:446 + index * 16 + 16]
    ptype = entry[4]
    start, size = struct.unpack("<II", entry[8:16])
    print("part %d: tipo=0x%02x start=%d size=%d" % (index + 1, ptype,
                                                     start, size))
print("LBA 1 (512..527):", head[512:528].hex())
print("LBA 1 magic:", head[512:520])