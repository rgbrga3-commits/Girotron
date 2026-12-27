#!/usr/bin/env python3
"""S61: inspecciona a RAM-root (modo/tamanho) dos caminhos que a sonda do HP
mostrou corrompidos: /dev/null, /tmp, /var/run, /etc/passwd,
/usr/pkg/etc/system.conf.d/* e /service/bcm5762.

Uso: python3 _tools/tmp-s61-inspec.py <root.mfs>
"""
import importlib.util
import sys
from pathlib import Path

AQUI = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location(
    "rr", str(AQUI / "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

S_IFMT = 0o170000
TIPOS = {0o040000: "dir", 0o100000: "reg", 0o020000: "chr", 0o060000: "blk",
         0o010000: "fifo", 0o120000: "lnk", 0o140000: "sock"}

CAMINHOS = [
    "/", "/dev", "/dev/null", "/dev/zero", "/dev/tty00", "/dev/console",
    "/dev/klog", "/dev/ip", "/tmp", "/var/run", "/etc/passwd",
    "/etc/inet.conf", "/usr/pkg", "/usr/pkg/etc",
    "/usr/pkg/etc/system.conf.d", "/usr/pkg/etc/system.conf.d/inet",
    "/usr/pkg/etc/system.conf.d/bcm5762",
    "/etc/system.conf.d/bcm5762", "/etc/system.conf.d/inet",
    "/service/bcm5762", "/service/rtl8169", "/etc/girotron-netinit",
    "/var/log/messages",
]


def main():
    with open(sys.argv[1], "rb") as f:
        sb = rr.read_super(f)
        print("ninodes=%d zonas=%d bloco=%d" % (sb["ninodes"], sb["zones"],
                                               sb["block_size"]))
        for caminho in CAMINHOS:
            try:
                ino = rr.resolve(f, sb, caminho)
            except ValueError as erro:
                print("%-40s AUSENTE (%s)" % (caminho, erro))
                continue
            modo = ino["mode"]
            print("%-40s ino=%-5d %s %04o nlinks=%d uid=%d gid=%d size=%d"
                  % (caminho, ino["ino"], TIPOS.get(modo & S_IFMT, "?"),
                     modo & 0o7777, ino["nlinks"], ino["uid"], ino["gid"],
                     ino["size"]))
        print("== /dev ==")
        dev = rr.resolve(f, sb, "/dev")
        for filho, nome in sorted(rr.list_dir(f, sb, dev), key=lambda x: x[1]):
            i = rr.read_inode(f, sb, filho)
            print("  %-20s %s %04o" % (nome, TIPOS.get(i["mode"] & S_IFMT, "?"),
                                       i["mode"] & 0o7777))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
