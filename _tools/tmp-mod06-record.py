#!/usr/bin/env python3
"""Mostra o registo cd9660 do MOD06_MEMORY (extensao e tamanho, LE e BE)."""
import struct
import sys
from pathlib import Path

BLOCK = 2048


def main():
    for name in sys.argv[1:]:
        path = Path(name)
        with open(path, "rb") as handle:
            handle.seek(16 * BLOCK)
            pvd = handle.read(BLOCK)
            root = pvd[156:190]
            root_lba = struct.unpack_from("<I", root, 2)[0]
            root_size = struct.unpack_from("<I", root, 10)[0]
            handle.seek(root_lba * BLOCK)
            data = handle.read(root_size)
            index = 0
            while index < len(data):
                length = data[index]
                if length == 0:
                    index = ((index // BLOCK) + 1) * BLOCK
                    continue
                record = data[index:index + length]
                name_length = record[32]
                entry = record[33:33 + name_length]
                if entry == b"MOD06_MEMORY;1":
                    extent_le = struct.unpack_from("<I", record, 2)[0]
                    extent_be = struct.unpack_from(">I", record, 6)[0]
                    size_le = struct.unpack_from("<I", record, 10)[0]
                    size_be = struct.unpack_from(">I", record, 14)[0]
                    print(path.name)
                    print("  extent LE={} BE={}".format(extent_le, extent_be))
                    print("  size   LE={} BE={} match={}".format(
                        size_le, size_be, size_le == size_be))
                    print("  blocks={} end block={}".format(
                        (size_le + BLOCK - 1) // BLOCK,
                        extent_le + (size_le + BLOCK - 1) // BLOCK))
                    break
                index += length
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
