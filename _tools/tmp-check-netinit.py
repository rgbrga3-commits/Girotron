#!/usr/bin/env python3
"""Mostra o tamanho/marcas do /etc/girotron-netinit na RAM-root extraida."""
import importlib.util

spec = importlib.util.spec_from_file_location(
    "rr", "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/"
          "Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open("/tmp/chk-root.mfs", "rb")
sb = rr.read_super(f)
inode = rr.resolve(f, sb, "/etc/girotron-netinit")
data = rr.read_file(f, sb, inode)
print("tamanho netinit:", inode["size"])
print("net_console:", b"net_console" in data,
      "| try_driver:", b"try_driver" in data,
      "| 0|16|215:", b"0|16|215" in data)