#!/usr/bin/env python3
"""Mostra a tabela de particoes MBR (sector 0) de uma imagem GiroTron."""
import sys

SECTOR = 512


def main():
    with open(sys.argv[1], "rb") as f:
        f.seek(0)
        s = f.read(SECTOR)
    print("sig = 0x%04x" % int.from_bytes(s[510:512], "little"))
    print("table:", s[446:510].hex())
    for i in range(4):
        e = s[446 + 16 * i:446 + 16 * (i + 1)]
        if e[4] == 0:
            print("  entry %d: vazio" % i)
            continue
        start = int.from_bytes(e[8:12], "little")
        count = int.from_bytes(e[12:16], "little")
        print("  entry %d: flags=0x%02x type=0x%02x start_lba=%d sectors=%d"
              % (i, e[0], e[4], start, count))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
