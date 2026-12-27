#!/usr/bin/env python3
"""S49 (2026-12-24): dao o kernel call EXIT aos servicos do caminho da rede.

Le a RAM-root extraida (img-root.mfs) e escreve em _tools/tmp-s49/ as versoes
novas de:

  etc/system.conf              -> `service inet` ganha `system EXIT;`
  etc/system.conf.d/rtl8169    -> linha EXIT no `system`
  etc/system.conf.d/e1000      -> idem
  etc/system.conf.d/rtl8139    -> idem
  etc/system.conf.d/virtio_net -> idem

Sem isto o `exit()` / `_exit()` / `panic()` de um servico SEF (libsys/sef.c:
sef_exit -> sys_exit = pedido 53) e' NEGADO pelo kernel (ECALLDENIED) e o
sef_exit fica em `for(;;) { }` a queimar CPU ate' o RS mandar SIGKILL 2 s
depois.  `system EXIT;` so' passa a significar alguma coisa com o
/bin/service novo (tmp-s49-service-exit-patch.py: system_tab[]).
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "rr", os.path.join(HERE, "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

OUT = os.path.join(HERE, "tmp-s49")
os.makedirs(OUT, exist_ok=True)

DRIVERS = ["rtl8169", "e1000", "rtl8139", "virtio_net"]


def get(f, sb, path):
    return rr.read_file(f, sb, rr.resolve(f, sb, path))


def edit_system_conf(data):
    old = b"service inet\n{\n\tuid 0;\n};\n"
    new = (b"service inet\n{\n\tuid 0;\n"
           b"\t# S49 (2026-12-24): exit()/panic() de um servico SEF -> sef_exit\n"
           b"\t# -> sys_exit (pedido 53).  Sem EXIT o kernel nega, o sef_exit\n"
           b"\t# fica em for(;;) e o RS so' o mata por SIGKILL 2 s depois.\n"
           b"\tsystem\n\t\tEXIT\t\t# 53\n\t;\n};\n")
    if b"EXIT" in data and b"service inet" in data:
        i = data.index(b"service inet")
        if b"EXIT" in data[i:i + 400]:
            return data, "ja' tinha EXIT"
    if data.count(old) != 1:
        raise SystemExit("etc/system.conf: bloco `service inet` nao encontrado")
    return data.replace(old, new), "EXIT acrescentado a service inet"


def edit_driver_conf(name, data):
    if b"EXIT" in data:
        return data, "ja' tinha EXIT"
    lines = data.split(b"\n")
    for i, line in enumerate(lines):
        if b"DEVIO" in line:
            indent = line[:len(line) - len(line.lstrip())]
            extra = indent + b"EXIT            # 53 (S49: exit()/panic() do SEF)\n"
            lines.insert(i + 1, extra.rstrip(b"\n"))
            return b"\n".join(lines), "EXIT acrescentado"
    raise SystemExit("%s: linha DEVIO nao encontrada" % name)


def main():
    mfs = sys.argv[1] if len(sys.argv) > 1 else os.path.join(HERE, "tmp-s48", "v.mfs")
    f = open(mfs, "rb")
    sb = rr.read_super(f)
    data, msg = edit_system_conf(get(f, sb, "etc/system.conf"))
    raw = data if isinstance(data, bytes) else data.encode("latin-1")
    p = os.path.join(OUT, "system.conf")
    open(p, "wb").write(raw)
    print("etc/system.conf: %s (%d bytes)" % (msg, len(raw)))
    for d in DRIVERS:
        path = "etc/system.conf.d/" + d
        raw = get(f, sb, path)
        new, msg = edit_driver_conf(d, raw)
        open(os.path.join(OUT, "system.conf.d." + d), "wb").write(new)
        print("%s: %s (%d -> %d bytes)" % (path, msg, len(raw), len(new)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
