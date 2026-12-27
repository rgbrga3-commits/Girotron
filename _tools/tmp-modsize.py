#!/usr/bin/env python3
"""Imprime tamanhos dos modulos (KERNEL/BOOT/MODxx) de uma imagem GiroTron."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import replace_girotron_ramroot as rr  # noqa: E402

NAMES = [b"BOOT", b"KERNEL", b"MOD01_DS", b"MOD05_VFS", b"MOD06_MEMORY",
         b"MOD09_VM", b"MOD11_INIT"]


def main():
    for img in sys.argv[1:]:
        print("== %s" % os.path.basename(img))
        with open(img, "rb") as f:
            volume = rr.read_volume(f)
            for name in NAMES:
                try:
                    m = rr.locate_module(f, volume, name)
                    print("  %-14s %10d" % (name.decode(), m["size"]))
                except Exception as exc:  # noqa: BLE001
                    print("  %-14s ERR %s" % (name.decode(), exc))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
