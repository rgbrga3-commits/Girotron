#!/usr/bin/env python3
"""Extrai um ficheiro da RAM-root: tmp-dump-ramroot.py <root.mfs> <caminho> <saida>"""
import importlib.util
import sys

spec = importlib.util.spec_from_file_location(
    "rr", "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/"
          "Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open(sys.argv[1], "rb")
sb = rr.read_super(f)
data = rr.read_file(f, sb, rr.resolve(f, sb, sys.argv[2]))
open(sys.argv[3], "wb").write(data)
print("%s -> %s (%d bytes)" % (sys.argv[2], sys.argv[3], len(data)))
