#!/usr/bin/env python3
"""Procura strings de comando no modulo BOOT (monitor) de uma imagem."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import replace_girotron_ramroot as rr  # noqa: E402

KEYS = [b"nextboot", b"Pular", b"reboot", b"command_nextboot"]


def main():
    for img in sys.argv[1:]:
        with open(img, "rb") as f:
            vol = rr.read_volume(f)
            m = rr.locate_module(f, vol, b"BOOT")
            f.seek(m["extent"] * rr.BLOCK_SIZE)
            data = f.read(m["size"])
        print("%s BOOT=%d %s" % (os.path.basename(img), m["size"],
                                 " ".join("%s=%d" % (k.decode(), data.count(k))
                                          for k in KEYS)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())