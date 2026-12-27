#!/usr/bin/env python3
"""Procura o inicio do modelo dentro de uma regiao (offset,tamanho) da imagem."""
import sys

MODEL = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/models/TinyChat15M.bin"
IMG = sys.argv[1]
OFF = int(sys.argv[2])
SIZE = int(sys.argv[3])


def main():
    with open(MODEL, "rb") as mf:
        needle = mf.read(64)
    with open(IMG, "rb") as f:
        f.seek(OFF)
        data = f.read(SIZE)
    idx = data.find(needle)
    print("needle=%s region_off=%d size=%d found=%s"
          % (needle[:8].hex(), OFF, SIZE, idx))
    if idx >= 0:
        print("  absolute offset = %d (0x%x)" % (OFF + idx, OFF + idx))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
