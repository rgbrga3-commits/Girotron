#!/usr/bin/env python3
"""Marca um cluster livre como fim-de-cadeia em todas as copias da FAT.

Controlo negativo do teste de consistencia: cria exactamente o defeito que uma
gravacao interrompida produzia antes da correcao -- um cluster alocado que
nenhum ficheiro referencia ("ficheiro perdido" no scandisk do Windows). Se o
fsck.vfat nao acusar isto, o teste nao prova nada.

Uso: poke_fat_orphan.py <imagem>
Imprime o numero do cluster marcado.
"""

import struct
import sys


def main(path):
    with open(path, "r+b") as image:
        boot = image.read(512)
        if len(boot) < 512 or boot[510] != 0x55 or boot[511] != 0xAA:
            raise SystemExit("nao parece um volume FAT")
        bytes_per_sector = struct.unpack_from("<H", boot, 11)[0]
        sectors_per_cluster = boot[13]
        reserved = struct.unpack_from("<H", boot, 14)[0]
        num_fats = boot[16]
        root_entries = struct.unpack_from("<H", boot, 17)[0]
        total16 = struct.unpack_from("<H", boot, 19)[0]
        fat16_size = struct.unpack_from("<H", boot, 22)[0]
        fat_size = fat16_size or struct.unpack_from("<I", boot, 36)[0]
        total = total16 or struct.unpack_from("<I", boot, 32)[0]
        root_sectors = (root_entries * 32 + bytes_per_sector - 1) // bytes_per_sector
        data_lba = reserved + num_fats * fat_size + root_sectors
        clusters = (total - data_lba) // sectors_per_cluster
        if clusters < 4085:
            raise SystemExit("FAT12 nao suportado neste controlo negativo")
        bits = 16 if clusters < 65525 else 32
        entry_bytes = bits // 8
        fat_start = reserved * bytes_per_sector

        def read_entry(cluster):
            offset = fat_start + cluster * entry_bytes
            image.seek(offset)
            raw = image.read(entry_bytes)
            if len(raw) != entry_bytes:
                raise SystemExit("FAT truncada")
            if bits == 32:
                return struct.unpack("<I", raw)[0] & 0x0FFFFFFF
            return struct.unpack("<H", raw)[0]

        target = None
        for cluster in range(clusters + 1, 1, -1):
            if read_entry(cluster) == 0:
                target = cluster
                break
        if target is None:
            raise SystemExit("sem clusters livres")

        eoc = 0x0FFFFFFF if bits == 32 else 0xFFFF
        for copy in range(num_fats):
            offset = fat_start + copy * fat_size * bytes_per_sector
            offset += target * entry_bytes
            image.seek(offset)
            if bits == 32:
                image.write(struct.pack("<I", eoc))
            else:
                image.write(struct.pack("<H", eoc))
        print(target)


if __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("uso: poke_fat_orphan.py <imagem>")
    main(sys.argv[1])