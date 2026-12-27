#!/usr/bin/env python3
# S44Z-2: listar a RAM-root e procurar os comandos que o netinit usa.
import importlib.util
import os

T = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "rr", os.path.join(T, "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open(os.path.join(T, "tmp-q-root.mfs"), "rb")
sb = rr.read_super(f)
procurados = ["ifconfig", "netstat", "dhcpd", "service", "sh", "awk", "sed",
              "ping", "add_route", "date", "sleep", "inet", "sonda"]
for d in ["/", "/bin", "/sbin", "/usr", "/usr/bin", "/usr/sbin", "/service",
          "/etc", "/etc/system.conf.d", "/var/run"]:
    try:
        ino = rr.resolve(f, sb, d)
        ent = rr.list_dir(f, sb, ino)
        nomes = sorted([e[1] for e in ent])
        print("== %s (%d) ==" % (d, len(nomes)))
        print(" ".join(nomes))
        for p in procurados:
            if p in nomes:
                d2 = rr.resolve(f, sb, (d.rstrip("/") + "/" + p))
                pass
    except Exception as exc:
        print("== %s: ERRO %s" % (d, exc))
print("== conteudo ==")
for p in ["etc/inet.conf", "etc/girotron-net-pci", "etc/girotron-net-enable",
          "etc/dhcpd.conf", "etc/rc.local"]:
    try:
        d = rr.read_file(f, sb, rr.resolve(f, sb, p))
        print("--- %s (%d) ---" % (p, len(d)))
        print(d.decode("latin-1").replace("\r", "")[:1200])
    except Exception as exc:
        print("--- %s: %s" % (p, exc))
