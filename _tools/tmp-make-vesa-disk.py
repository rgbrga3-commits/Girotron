#!/usr/bin/env python3
"""Cria um disco fixo sintetico (MBR com particao 1 em LBA 2048) com o registo
de video no LBA 1 -- para o ensaio do monitor (girotron_vesa_record).

Uso: python3 tmp-make-vesa-disk.py <saida.img> [largura] [altura] [bpp]
"""
import struct
import sys
from pathlib import Path

MAGIC = b"GTVESA01"
SECTOR = 512


def main():
    path = Path(sys.argv[1])
    width = int(sys.argv[2]) if len(sys.argv) > 2 else 800
    height = int(sys.argv[3]) if len(sys.argv) > 3 else 600
    bpp = int(sys.argv[4]) if len(sys.argv) > 4 else 32
    size = 32 * 1024 * 1024
    image = bytearray(size)
    # MBR: particao 1 tipo 0x0C (FAT32 LBA) em LBA 2048.
    entry = bytearray(16)
    entry[0] = 0x00
    entry[4] = 0x0C
    struct.pack_into("<II", entry, 8, 2048, (size // SECTOR) - 2048 - 1)
    image[446:462] = entry
    image[510] = 0x55
    image[511] = 0xAA
    # Registo no LBA 1 (formato do desktop: video_record_write).
    record = bytearray(SECTOR)
    record[0:8] = MAGIC
    struct.pack_into("<I", record, 8, width)
    struct.pack_into("<I", record, 12, height)
    struct.pack_into("<I", record, 16, bpp)
    total = sum(record[0:20]) & 0xFFFFFFFF
    struct.pack_into("<I", record, 20, total)
    image[SECTOR:2 * SECTOR] = record
    path.write_bytes(image)
    print("disco de teste: %s (%d B), registo GTVESA01 %dx%dx%d soma=%d" % (
        path, size, width, height, bpp, total))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())