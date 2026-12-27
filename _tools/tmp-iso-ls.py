#!/usr/bin/env python3
"""Lista a raiz do ISO de uma imagem GiroTron (nome, LBA, bytes).
"""
import struct
import sys
from pathlib import Path

BLOCK = 2048


def read_block(handle, lba):
    handle.seek(lba * BLOCK)
    return handle.read(BLOCK)


def records(handle, lba, size):
    data = b""
    handle.seek(lba * BLOCK)
    remaining = size
    while remaining > 0:
        chunk = handle.read(min(remaining, 64 * BLOCK))
        if not chunk:
            break
        data += chunk
        remaining -= len(chunk)
    index = 0
    while index < len(data):
        length = data[index]
        if length == 0:
            index = ((index // BLOCK) + 1) * BLOCK
            continue
        record = data[index:index + length]
        extent = struct.unpack_from("<I", record, 2)[0]
        size_field = struct.unpack_from("<I", record, 10)[0]
        flags = record[25]
        name_length = record[32]
        name = record[33:33 + name_length]
        yield name, extent, size_field, flags
        index += length


def main():
    path = Path(sys.argv[1])
    with open(path, "rb") as handle:
        pvd = read_block(handle, 16)
        root = pvd[156:190]
        root_lba = struct.unpack_from("<I", root, 2)[0]
        root_size = struct.unpack_from("<I", root, 10)[0]
        print("{}: root dir LBA {} size {}".format(path.name, root_lba, root_size))
        print("  {:32s} {:>8s} {:>12s} {:>12s}".format("nome", "LBA", "bytes", "fim LBA"))
        entries = []
        for name, extent, size_field, flags in records(handle, root_lba, root_size):
            text = name.decode("ascii", "replace") if name not in (b"\x00", b"\x01") else "."
            entries.append((extent, text, size_field))
        entries.sort()
        for extent, text, size_field in entries:
            end = extent + (size_field + BLOCK - 1) // BLOCK
            print("  {:32s} {:8d} {:12d} {:12d}".format(text, extent, size_field, end))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
