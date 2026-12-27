#!/usr/bin/env python3
# S44Z-2: o que a imagem entregavel tem (netinit, rc.local, desktop, drivers).
import hashlib
import importlib.util
import os
import sys

T = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "rr", os.path.join(T, "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)


def sha(b):
    return hashlib.sha256(b).hexdigest()


f = open(os.path.join(T, "tmp-q-root.mfs"), "rb")
sb = rr.read_super(f)
print("=== ficheiros na RAM-root da imagem ===")
for p in ["etc/girotron-netinit", "usr/etc/rc.local", "usr/bin/girotron",
          "service/e1000", "service/rtl8169", "service/rtl8139",
          "service/virtio_net", "service/inet", "service/dhcpd",
          "service/pci", "bin/service", "bin/ifconfig", "usr/bin/dhcpd",
          "etc/inet.conf", "etc/girotron-net-pci", "etc/girotron-net-enable",
          "etc/system.conf.d/inet", "etc/system.conf.d/e1000",
          "etc/system.conf.d/rtl8169", "usr/bin/netstat", "bin/netstat"]:
    try:
        d = rr.read_file(f, sb, rr.resolve(f, sb, p))
        print("%-30s %8d  %s" % (p, len(d), sha(d)))
    except Exception as exc:
        print("%-30s AUSENTE/ERRO: %s" % (p, exc))
print("=== ficheiros do projeto (referencia) ===")
for name, path in [("girotron-netinit.sh", T + "/../minix/releasetools/girotron-netinit.sh"),
                   ("girotron-15b-rc.local", T + "/../minix/releasetools/girotron-15b-rc.local")]:
    d = open(path, "rb").read()
    print("%-30s %8d  %s" % (name, len(d), sha(d)))
