#!/usr/bin/env python3
"""Procura o modelo TinyChat15M.bin dentro de uma imagem (padrao do inicio)."""
import sys

MODEL = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/models/TinyChat15M.bin"
IMG = sys.argv[1]


def main():
    with open(MODEL, "rb") as mf:
        needle = mf.read(96)
    chunk = 4 << 20
    overlap = len(needle) - 1
    carry = b""
    off = 0
    found = []
    with open(IMG, "rb") as f:
        while True:
            data = carry + f.read(chunk)
            if not data:
                break
            idx = data.find(needle)
            while idx >= 0:
                found.append(off - len(carry) + idx)
                idx = data.find(needle, idx + 1)
            off += len(data) - len(carry)
            carry = data[-overlap:]
    print("needle=%s... occurrences=%d" % (needle[:8].hex(), len(found)))
    for o in found[:8]:
        print("  found at %d (0x%x)" % (o, o))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
