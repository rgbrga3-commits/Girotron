#!/usr/bin/env python3
"""Marca no MBR a particao FAT32 (tipo 0x0C) anexada ao fim da imagem.

A imagem GiroTron tem o ISO9660 (entrada 0, tipo 0x81), a HDC crua (entrada 1,
0xDA) e o log de arranque (entrada 2, 0xDB). A entrada 3 do MBR esta livre; este
passo escreve-a a apontar para a FAT32 com o modelo colada ao fim do ficheiro.

Uso:
    python3 Add-GiroTron-Llama2ModelPartition.py <imagem.img> <tamanho_MiB>
"""
import os
import struct
import sys

SECTOR = 512
MBR_OFF = 446
ENTRY = 3


def main():
    img = sys.argv[1]
    size_mb = int(sys.argv[2])
    size = os.path.getsize(img)
    part_bytes = size_mb * 1024 * 1024
    if part_bytes > size:
        raise SystemExit("a imagem e' menor que a particao (%d < %d)" % (size, part_bytes))
    rest = size - part_bytes
    if rest % SECTOR:
        raise SystemExit("a particao nao esta alinhada ao sector (resto=%d)" % (rest % SECTOR))
    start_lba = rest // SECTOR
    sectors = part_bytes // SECTOR
    if start_lba > 0xFFFFFFFF or sectors > 0xFFFFFFFF:
        raise SystemExit("fora do alcance do campo LBA do MBR")

    with open(img, "r+b") as f:
        f.seek(0)
        mbr = bytearray(f.read(SECTOR))
        if mbr[510:512] != b"\x55\xaa":
            raise SystemExit("imagem sem assinatura MBR 0x55AA")
        off = MBR_OFF + 16 * ENTRY
        if mbr[off + 4] != 0:
            raise SystemExit("entrada %d do MBR ja ocupada (type=0x%02x)"
                             % (ENTRY, mbr[off + 4]))
        entry = bytearray(16)
        entry[0] = 0x00                  # nao arrancavel
        entry[1:4] = b"\x00\x02\x00"     # CHS inicio (como as entradas existentes)
        entry[4] = 0x0C                  # FAT32 LBA
        entry[5:8] = b"\xfe\xff\xff"     # CHS fim
        entry[8:12] = struct.pack("<I", start_lba)
        entry[12:16] = struct.pack("<I", sectors)
        mbr[off:off + 16] = entry
        f.seek(0)
        f.write(mbr)
    print("FAT32 (0x0C) na entrada %d do MBR: start_lba=%d sectors=%d (%d MiB)"
          % (ENTRY, start_lba, sectors, size_mb))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
