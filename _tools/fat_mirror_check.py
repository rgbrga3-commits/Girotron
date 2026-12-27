#!/usr/bin/env python3
"""Compara as copias da FAT (FAT#0 vs FAT#1..N) numa imagem FAT12/16/32.

Se a biblioteca GiroTron escrever apenas a FAT#0, o Windows 10 (que tem duas
copias por omissao) ve o volume inconsistente, manda "reparar" e o ficheiro
gravado aparece cortado/corrompido. Este teste compara as copias byte a byte.

Uso: python _tools/fat_mirror_check.py <imagem-fat>
Saida: MIRROR_OK | MIRROR_DIFF (codigo 1) | MIRROR_UNICO (codigo 0)
"""
import struct
import sys
from pathlib import Path


def main(argv):
    if len(argv) != 2:
        print(__doc__)
        return 2
    data = Path(argv[1]).read_bytes()
    if data[510:512] != b"\x55\xaa":
        print("nao e uma imagem FAT (falta 0x55AA)")
        return 2
    bps = struct.unpack_from("<H", data, 11)[0]
    spc = data[13]
    reserved = struct.unpack_from("<H", data, 14)[0]
    num_fats = data[16]
    root_entries = struct.unpack_from("<H", data, 17)[0]
    fat_sectors = struct.unpack_from("<H", data, 22)[0] or \
        struct.unpack_from("<I", data, 36)[0]
    total = struct.unpack_from("<H", data, 19)[0] or \
        struct.unpack_from("<I", data, 32)[0]
    data_lba = reserved + num_fats * fat_sectors + \
        (root_entries * 32 + bps - 1) // bps
    clusters = (total - data_lba) // spc
    fat_bits = 12 if clusters < 4085 else (16 if clusters < 65525 else 32)

    print("setor={} spc={} reservados={} fats={} fat_sectors={} clusters={} "
          "tipo=FAT{}".format(bps, spc, reserved, num_fats, fat_sectors,
                              clusters, fat_bits))
    if num_fats < 2:
        print("MIRROR_UNICO (volume com uma so FAT)")
        return 0

    start = reserved * bps
    length = fat_sectors * bps
    first = data[start:start + length]
    diffs = 0
    for index in range(1, num_fats):
        offset = start + index * length
        other = data[offset:offset + length]
        diffs += sum(1 for a, b in zip(first, other) if a != b)
    if diffs == 0:
        print("MIRROR_OK")
        return 0

    print("MIRROR_DIFF={}".format(diffs))
    if fat_bits == 32:
        for cluster in range(2, min(clusters + 2, 4096)):
            entry = cluster * 4
            if entry + 4 > length:
                break
            left = struct.unpack_from("<I", first, entry)[0]
            right = struct.unpack_from("<I", data, start + length + entry)[0]
            if left != right:
                print("  cluster {}: FAT#0={:#010x} FAT#1={:#010x}".format(
                    cluster, left, right))
    return 1


if __name__ == "__main__":
    sys.exit(main(sys.argv))