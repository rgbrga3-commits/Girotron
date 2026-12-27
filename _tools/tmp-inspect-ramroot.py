#!/usr/bin/env python3
"""Inspecciona ficheiros da RAM-root extraida (/tmp/chk-root.mfs)."""
import importlib.util

spec = importlib.util.spec_from_file_location(
    "rr", "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/"
          "Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open("/tmp/chk-root.mfs", "rb")
sb = rr.read_super(f)
paths = ["/etc/ttys", "/etc/inittab", "/bin/service", "/usr/bin/service",
         "/usr/bin/grep", "/bin/mkdir", "/usr/bin/sed", "/bin/cat",
         "/usr/bin/awk", "/bin/kill", "/usr/bin/kill", "/usr/bin/date",
         "/usr/bin/head", "/bin/echo", "/usr/bin/netstat", "/usr/bin/ping",
         "/usr/bin/ps", "/usr/bin/mount", "/usr/bin/umount"]
for path in paths:
    try:
        inode = rr.resolve(f, sb, path)
        data = rr.read_file(f, sb, inode)
        print("EXISTE", path, inode["size"])
        if path in ("/etc/ttys", "/etc/inittab"):
            print(data.decode("latin-1"))
    except Exception:
        print("falta", path)