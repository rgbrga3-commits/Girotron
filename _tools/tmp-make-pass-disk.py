#!/usr/bin/env python3
"""Cria um disco de teste com o registo da SENHA no LBA 2 (e o do VBE no LBA 1).

Formato igual ao do desktop (pass_record_write):
  0..7 "GTPASS01"; 8 versao=1; 9 kdf=1; 10..11 iteracoes (LE);
  12..27 salt; 28..59 hash = SHA-256 iterado com salt; 60..63 CRC32 (LE).

Uso: python3 tmp-make-pass-disk.py <saida.img> <senha> [largura altura bpp]
"""
import hashlib
import struct
import sys
import zlib
from pathlib import Path

SECTOR = 512
ITERATIONS = 1000


def kdf(password, salt, iterations):
    out = hashlib.sha256(salt + password.encode()).digest()
    for _ in range(1, iterations):
        out = hashlib.sha256(out + salt).digest()
    return out


def main():
    path = Path(sys.argv[1])
    password = sys.argv[2]
    width = int(sys.argv[3]) if len(sys.argv) > 3 else 0
    height = int(sys.argv[4]) if len(sys.argv) > 4 else 0
    bpp = int(sys.argv[5]) if len(sys.argv) > 5 else 32
    size = 32 * 1024 * 1024
    image = bytearray(size)
    entry = bytearray(16)
    entry[4] = 0x0C
    struct.pack_into("<II", entry, 8, 2048, (size // SECTOR) - 2048 - 1)
    image[446:462] = entry
    image[510] = 0x55
    image[511] = 0xAA
    if width and height:
        vbe = bytearray(SECTOR)
        vbe[0:8] = b"GTVESA01"
        struct.pack_into("<III", vbe, 8, width, height, bpp)
        struct.pack_into("<I", vbe, 20, sum(vbe[0:20]) & 0xFFFFFFFF)
        image[SECTOR:2 * SECTOR] = vbe
    salt = bytes((i * 37 + 11) & 0xFF for i in range(16))
    digest = kdf(password, salt, ITERATIONS)
    rec = bytearray(SECTOR)
    rec[0:8] = b"GTPASS01"
    rec[8] = 1
    rec[9] = 1
    struct.pack_into("<H", rec, 10, ITERATIONS)
    rec[12:28] = salt
    rec[28:60] = digest
    struct.pack_into("<I", rec, 60, zlib.crc32(bytes(rec[0:60])) & 0xFFFFFFFF)
    image[2 * SECTOR:3 * SECTOR] = rec
    path.write_bytes(image)
    print("disco de senha: %s (LBA 2, iters=%d, hash=%s...)" % (
        path, ITERATIONS, digest.hex()[:16]))
    if width and height:
        print("registo VBE no LBA 1: %dx%dx%d" % (width, height, bpp))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())