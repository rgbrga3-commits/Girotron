#!/usr/bin/env python3
"""Compara duas RAM-roots (root.mfs) por blocos de 1 MiB."""
import sys

CHUNK = 1 << 20


def main():
    first = open(sys.argv[1], "rb")
    second = open(sys.argv[2], "rb")
    index = 0
    chunks = []
    while True:
        left = first.read(CHUNK)
        right = second.read(CHUNK)
        if not left and not right:
            break
        if left != right:
            chunks.append(index)
        index += 1
    print("blocos de 1 MiB diferentes: {} de {}".format(len(chunks), index))
    ranges = []
    for value in chunks:
        if ranges and value == ranges[-1][1] + 1:
            ranges[-1][1] = value
        else:
            ranges.append([value, value])
    for low, high in ranges:
        print("  {:5d}..{:5d} MiB  ({} MiB)".format(low, high, high - low + 1))
    first.close()
    second.close()


main()
