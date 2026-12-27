#!/usr/bin/env python3
"""Mostra o tipo e o numero de dispositivo (rdev) de nos da RAM-root.

Uso: tmp-devstat.py <root.mfs> <caminho>...
O inode MFS v3 guarda o dev number em i_zone[0] (major = dev >> 8).
"""
import importlib.util
import sys

spec = importlib.util.spec_from_file_location(
    "rr", "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/"
          "Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open(sys.argv[1], "rb")
sb = rr.read_super(f)
for p in sys.argv[2:]:
    try:
        ino = rr.resolve(f, sb, p)
    except Exception as exc:
        print("%-16s ERRO %s" % (p, exc))
        continue
    mode = ino["mode"] & 0o170000
    z = ino["zones"]
    kind = {0o020000: "chr", 0o060000: "blk", 0o040000: "dir",
            0o100000: "reg"}.get(mode, "mode=%o" % mode)
    dev = z[0]
    print("%-16s ino=%-5d %s rdev=%d major=%d minor=%d zones=%s" %
          (p, ino["ino"], kind, dev, dev >> 8, dev & 0xFF, z[:3]))
