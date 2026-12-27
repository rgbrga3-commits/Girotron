#!/usr/bin/env python3
"""Lista/cat ficheiros da RAM-root (S46). Uso:
    python listconf.py <root.mfs> <caminho>...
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
        data = rr.read_file(f, sb, rr.resolve(f, sb, p))
        print("===== %s (%d bytes) =====" % (p, len(data)))
        print(data.decode("latin-1").replace("\r", ""))
    except Exception as exc:
        print("===== %s: %s" % (p, exc))
