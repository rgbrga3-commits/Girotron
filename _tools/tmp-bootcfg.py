#!/usr/bin/env python3
"""Imprime o BOOT.CFG (menu de arranque) de uma imagem GiroTron."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import replace_girotron_ramroot as rr  # noqa: E402


def main():
    img = sys.argv[1]
    with open(img, "rb") as disk:
        volume = rr.read_volume(disk)
        rec = rr.locate_boot_config(disk, volume)
        disk.seek(rec["extent"] * rr.BLOCK_SIZE)
        data = disk.read(rec["size"])
    for line in data.splitlines():
        s = line.decode("latin-1")
        if s.startswith("menu=") or s.startswith("default="):
            print(s)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
