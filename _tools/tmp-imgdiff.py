#!/usr/bin/env python3
"""Compara duas imagens GiroTron e mostra as primeiras diferencas."""
import sys

CHUNK = 1 << 20
LIMIT = 6 << 20


def main():
    fa = open(sys.argv[1], "rb")
    fb = open(sys.argv[2], "rb")
    off = 0
    first = None
    count = 0
    samples = []
    while off < LIMIT:
        da = fa.read(CHUNK)
        db = fb.read(CHUNK)
        if not da or not db:
            break
        n = min(len(da), len(db))
        for i in range(n):
            if da[i] != db[i]:
                count += 1
                if first is None:
                    first = off + i
                if len(samples) < 12:
                    samples.append((off + i, da[i], db[i]))
        off += len(da)
    print("first_diff_off=%s total_diff_upto_%d=%d" % (first, LIMIT, count))
    for o, x, y in samples:
        print("  off=%d (0x%x) ref=0x%02x other=0x%02x" % (o, o, x, y))
    fa.close()
    fb.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
