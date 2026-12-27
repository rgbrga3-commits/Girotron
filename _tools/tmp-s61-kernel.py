#!/usr/bin/env python3
"""S61: extrai o modulo KERNEL (ou outro) de uma imagem GiroTron.

Uso: python3 _tools/tmp-s61-kernel.py <imagem.img> <NOME> <saida>
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import replace_girotron_ramroot as rr  # noqa: E402


def main():
    img, nome, saida = sys.argv[1], sys.argv[2].encode(), sys.argv[3]
    with open(img, "rb") as f:
        volume = rr.read_volume(f)
        m = rr.locate_module(f, volume, nome)
        f.seek(m["extent"] * rr.BLOCK_SIZE)
        data = f.read(m["size"])
    with open(saida, "wb") as g:
        g.write(data)
    print("extraido: %s %d bytes" % (saida, len(data)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
