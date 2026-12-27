#!/usr/bin/env python3
"""Lista os drivers de rede e os labels do system.conf.d na RAM-root.

Uso: python3 tmp-list-net.py [root.mfs]
"""
import importlib.util
import sys

spec = importlib.util.spec_from_file_location(
    "rr", "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/"
          "Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/s44-root.mfs"
f = open(path, "rb")
sb = rr.read_super(f)
for name in ("rtl8139", "rtl8169", "e1000", "virtio_net", "dp8390",
             "inet", "pci", "acpi"):
    for base in ("/service/", "/etc/system.conf.d/"):
        p = base + name
        try:
            inode = rr.resolve(f, sb, p)
            print("EXISTE %-28s %d" % (p, inode["size"]))
        except Exception:
            print("falta  %s" % p)

if "--conf" in sys.argv:
    for name in ("rtl8139", "rtl8169", "e1000", "virtio_net"):
        p = "/etc/system.conf.d/" + name
        try:
            data = rr.read_file(f, sb, rr.resolve(f, sb, p))
            print("===== %s =====" % p)
            print(data.decode("latin-1"))
        except Exception as exc:
            print("falta  %s (%s)" % (p, exc))
