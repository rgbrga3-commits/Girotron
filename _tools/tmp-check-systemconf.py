#!/usr/bin/env python3
"""Procura entradas de rede/procfs em /etc/system.conf da RAM-root."""
import importlib.util

spec = importlib.util.spec_from_file_location(
    "rr", "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/"
          "Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open("/tmp/chk-root.mfs", "rb")
sb = rr.read_super(f)
inode = rr.resolve(f, sb, "/etc/system.conf")
text = rr.read_file(f, sb, inode).decode("latin-1")
blocks = text.split("\nservice ")
for block in blocks:
    head = block.split("\n", 1)[0]
    if any(word in head for word in ("procfs", "pci", "rtl", "e1000", "inet",
                                     "virtio", "fs_")):
        print("service " + head)
print("--- fs_16_29f no ficheiro:", "fs_16_29f" in text)
print("--- linhas com 'procfs':",
      [line.strip() for line in text.splitlines() if "procfs" in line])