#!/usr/bin/env python3
"""Extrai um ficheiro de um root.mfs: tmp-dumpfile.py <root.mfs> <caminho> <saida>"""
import hashlib
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def main():
    mfs = load("mfs", os.path.join(HERE, "Patch-GiroTron-RamRootFile.py"))
    with open(sys.argv[1], "rb") as stream:
        sb = mfs.read_super(stream)
        inode = mfs.resolve(stream, sb, sys.argv[2])
        data = mfs.read_file(stream, sb, inode)
    with open(sys.argv[3], "wb") as out:
        out.write(data)
    print("%s %d bytes sha=%s magic=%s mode=0o%o"
          % (sys.argv[2], len(data), hashlib.sha256(data).hexdigest()[:16],
             data[:4].hex(), inode["mode"]))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())