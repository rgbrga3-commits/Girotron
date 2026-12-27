#!/usr/bin/env python3
"""Lista as entradas do MBR de uma imagem de disco (offset/LBA/tipo/tamanho)."""
import struct
import sys

for p in sys.argv[1:]:
    with open(p, "rb") as f:
        mbr = f.read(512)
    print("== %s" % p)
    for i in range(4):
        e = mbr[446 + 16 * i:446 + 16 * (i + 1)]
        if not any(e):
            continue
        boot, typ = e[0], e[4]
        lba = struct.unpack("<I", e[8:12])[0]
        n = struct.unpack("<I", e[12:16])[0]
        print("  part%d boot=%02x tipo=%02x lba=%d setores=%d offset=%d tamanho=%.1f MB"
              % (i + 1, boot, typ, lba, n, lba * 512, n * 512 / 1048576.0))
