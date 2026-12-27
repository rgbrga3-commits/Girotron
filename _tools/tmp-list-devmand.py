#!/usr/bin/env python3
"""Lista /etc/devmand e /etc/devmand/scripts da RAM-root extraida."""
import importlib.util

spec = importlib.util.spec_from_file_location(
    "rr", "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/"
          "Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open("/tmp/chk-root.mfs", "rb")
sb = rr.read_super(f)


def walk(ino, path, depth=0):
    if depth > 3:
        return
    try:
        entries = rr.list_dir(f, sb, rr.read_inode(f, sb, ino))
    except Exception:
        return
    for child, name in entries:
        full = path + "/" + name
        inode = rr.read_inode(f, sb, child)
        isdir = (inode["mode"] & 0o170000) == 0o040000
        print("D" if isdir else "F", full, inode["size"])
        if isdir:
            walk(child, full, depth + 1)


for path in ("/etc/devmand", "/sys"):
    try:
        inode = rr.resolve(f, sb, path)
        walk(inode["ino"], path)
    except Exception as error:
        print("falta", path, error)