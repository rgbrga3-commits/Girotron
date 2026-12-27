#!/usr/bin/env python3
"""Compara duas imagens GiroTron sector a sector e le o descritor do ISO.
"""
import struct
import sys
from pathlib import Path

SECTOR = 512


def pvd(path):
    with open(path, "rb") as handle:
        handle.seek(16 * 2048)
        sector = handle.read(2048)
    return {
        "type": sector[0],
        "id": sector[1:6],
        "size_le": struct.unpack_from("<I", sector, 80)[0],
        "size_be": struct.unpack_from(">I", sector, 84)[0],
    }


def main():
    first = Path(sys.argv[1])
    second = Path(sys.argv[2])
    for path in (first, second):
        total = path.stat().st_size
        print("{}".format(path.name))
        print("  bytes={} sectors={} iso={}".format(
            total, total // SECTOR, pvd(path)))
    limits = min(first.stat().st_size, second.stat().st_size)
    diffs = []
    with open(first, "rb") as handle_a, open(second, "rb") as handle_b:
        index = 0
        while index * SECTOR < limits:
            data_a = handle_a.read(SECTOR)
            data_b = handle_b.read(SECTOR)
            if data_a != data_b:
                diffs.append(index)
            index += 1
    print("differing sectors: {}".format(len(diffs)))
    if not diffs:
        print("images identical in the compared range")
        return 0
    print("first LBA {} last LBA {}".format(diffs[0], diffs[-1]))
    ranges = [[diffs[0], diffs[0]]]
    for value in diffs[1:]:
        if value == ranges[-1][1] + 1:
            ranges[-1][1] = value
        else:
            ranges.append([value, value])
    for low, high in ranges[:25]:
        print("  LBA {:6d}..{:6d}  {:8d} sectors".format(
            low, high, high - low + 1))
    if len(ranges) > 25:
        print("  ... {} ranges total".format(len(ranges)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
