#!/usr/bin/env python3
"""Lista um diretorio da RAM-root (S46). Uso:
    python lsroot.py <root.mfs> <caminho>...
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
spec = importlib.util.spec_from_file_location(
    "rr", os.path.join(TOOLS, "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open(sys.argv[1], "rb")
sb = rr.read_super(f)
for p in sys.argv[2:]:
    try:
        inode = rr.resolve(f, sb, p)
        entries = rr.list_dir(f, sb, inode)
        print("== %s (%d) ==" % (p, len(entries)))
        for name, ino in entries:
            print("   %-24s %s" % (name, ino))
    except Exception as exc:
        print("== %s: %s" % (p, exc))
