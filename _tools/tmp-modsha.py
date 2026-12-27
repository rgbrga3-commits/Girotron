#!/usr/bin/env python3
"""sha256 dos modulos (KERNEL/VM/BOOT/...) de uma imagem GiroTron."""
import hashlib
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import replace_girotron_ramroot as rr  # noqa: E402

NAMES = [b"KERNEL", b"BOOT", b"MOD09_VM", b"MOD06_MEMORY"]


def main():
    for img in sys.argv[1:]:
        print("== %s" % os.path.basename(img))
        with open(img, "rb") as f:
            volume = rr.read_volume(f)
            for name in NAMES:
                m = rr.locate_module(f, volume, name)
                f.seek(m["extent"] * rr.BLOCK_SIZE)
                data = f.read(m["size"])
                print("  %-14s %10d %s" % (name.decode(), m["size"],
                                           hashlib.sha256(data).hexdigest()[:20]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
