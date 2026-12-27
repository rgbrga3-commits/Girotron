#!/usr/bin/env python3
"""Escreve um MBR com uma particao (sem tocar nos dados da particao).

Uso:
    python3 _tools/tests/make_mbr_partition.py <disco.img> <lba_inicial> \
        <setores> [tipo]

O tipo por omissao e 0x07 (NTFS/exFAT). Os campos CHS ficam com o marcador
"demasiado grande" (0xFE 0xFF 0xFF), que e o que os instaladores usam para
particoes acima do limite CHS; o MINIX (at_wini/ahci) e o QEMU usam o LBA.
"""

import struct
import sys
from pathlib import Path

SECTOR = 512


def main():
    if len(sys.argv) not in (4, 5):
        raise SystemExit(
            "uso: make_mbr_partition.py <disco.img> <lba> <setores> [tipo]")
    disk = Path(sys.argv[1])
    start = int(sys.argv[2], 0)
    length = int(sys.argv[3], 0)
    part_type = int(sys.argv[4], 0) if len(sys.argv) == 5 else 0x07
    if not disk.is_file():
        raise SystemExit("nao encontrei {}".format(disk))
    if start <= 0 or length <= 0 or start + length > 0xFFFFFFFF:
        raise SystemExit("geometria invalida (lba/setores)")

    mbr = bytearray(SECTOR)
    entry = bytearray(16)
    entry[0] = 0x00                 # nao arrancavel
    entry[1:4] = b"\xfe\xff\xff"    # CHS inicial (marcador)
    entry[4] = part_type
    entry[5:8] = b"\xfe\xff\xff"    # CHS final (marcador)
    struct.pack_into("<I", entry, 8, start)
    struct.pack_into("<I", entry, 12, length)
    mbr[446:462] = entry
    mbr[510:512] = b"\x55\xaa"

    with disk.open("r+b") as stream:
        stream.seek(0)
        stream.write(mbr)
    print("MBR: particao tipo 0x{:02x} em LBA {} ({} setores)".format(
        part_type, start, length))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())