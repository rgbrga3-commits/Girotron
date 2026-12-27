#!/usr/bin/env python3
"""S48: le a RAM-root extraida (img-root.mfs) -- drivers de rede, ACL PCI e
label.  Uso:
    python inspect.py <root.mfs> ls <caminho>
    python inspect.py <root.mfs> cat <caminho>...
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
cmd = sys.argv[2]

if cmd == "ls":
    for p in sys.argv[3:]:
        try:
            ino = rr.resolve(f, sb, p)
            print("== diretorio %s ==" % p)
            for child_ino, name in sorted(rr.list_dir(f, sb, ino),
                                         key=lambda e: e[1]):
                child = rr.read_inode(f, sb, child_ino)
                print("   %-28s %d" % (name, child.get("size", -1)))
        except Exception as exc:
            print("== %s: %s" % (p, exc))
elif cmd == "cat":
    for p in sys.argv[3:]:
        try:
            data = rr.read_file(f, sb, rr.resolve(f, sb, p))
            print("===== %s (%d bytes) =====" % (p, len(data)))
            print(data.decode("latin-1").replace("\r", ""))
        except Exception as exc:
            print("===== %s: %s" % (p, exc))
