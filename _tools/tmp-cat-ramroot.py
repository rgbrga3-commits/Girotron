#!/usr/bin/env python3
"""Mostra ficheiros da RAM-root: tmp-cat-ramroot.py <root.mfs> <caminho>...

Util para ver /etc/ttys, /etc/inittab, /etc/inet.conf, /etc/dhcpd.conf, etc.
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
        data = rr.read_file(f, sb, rr.resolve(f, sb, p))
        print("===== %s (%d bytes) =====" % (p, len(data)))
        print(data.decode("latin-1").replace("\r", ""))
    except Exception as exc:
        print("===== %s: %s" % (p, exc))
