#!/usr/bin/env python3
"""Lista um diretorio da RAM-root: tmp-lsdir-ramroot.py <root.mfs> <caminho>

Uso: saber que ficheiros existem em /etc ou /etc/system.conf.d sem arrancar
o MINIX.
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
ino = rr.resolve(f, sb, sys.argv[2])
for child, name in rr.list_dir(f, sb, ino):
    print("%s/%s (inode %d)" % (sys.argv[2].rstrip("/"), name, child))
