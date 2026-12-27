#!/usr/bin/env python3
"""S52 (2026-12-25): poe-se `system EXIT;` nos .conf dos servicos da rede.

O S49 ja' tinha feito as DUAS metades e nunca as juntou:
  * `commands/service/parse.c` ganhou `{ "EXIT", SYS_EXIT }` no
    `system_tab[]` (`tmp-s49-service-exit-patch.py`) e o `/bin/service` da
    imagem JA' TEM o nome (verificado com `tmp-s51-svcexit.py`:
    PRIVCTL/KILL/EXIT/UMAP/IRQCTL/DEVIO = True);
  * `tmp-s49-conf.py` gerou `etc/system.conf` + `etc/system.conf.d/<drv>`
    com EXIT em `_tools/tmp-s49/` -- mas os ficheiros NUNCA entraram na
    imagem (o `/etc/system.conf.d/rtl8169` do S51 ainda diz
    `system UMAP IRQCTL DEVIO;`), e o S49 concluiu "inocuo" sem o testar.

O que sobra: em cada `rede` ha' UM `SYSTEM: denied request 53 from <endpoint>`
(o laboratorio do S51, 25-12 13:05:21, `from 163916`; no S50 `from 163887`).
53 = SYS_EXIT.  Os drivers ja' nao chamam `exit()` no SIGTERM (GT-S48/S50) e o
inet ja' nao chama `sef_exit` no SIGTERM (GT-S51) -- o que resta e' o
`panic()` do driver a meio do derrube (`_exit(1)` -> `sef_exit` -> `sys_exit`
negado -> 53 + `for(;;)`), e o `panic()` so' sai limpo se a mascara tiver o
bit 53.  Aqui da'-se o bit: EXIT no `system` de

    etc/system.conf              -> service inet
    etc/system.conf.d/rtl8169    -> linha EXIT a seguir a DEVIO
    etc/system.conf.d/e1000
    etc/system.conf.d/rtl8139
    etc/system.conf.d/virtio_net

Le a RAM-root extraida (`--mfs <ficheiro>`) e escreve as versoes novas em
`_tools/tmp-s52/`.  Idempotente.
"""
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location(
    "rr", os.path.join(HERE, "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

OUT = os.path.join(HERE, "tmp-s52")
DRIVERS = ["rtl8169", "e1000", "rtl8139", "virtio_net"]


def get(f, sb, path):
    return rr.read_file(f, sb, rr.resolve(f, sb, path))


def edit_system_conf(data):
    if b"service inet" not in data:
        raise SystemExit("etc/system.conf sem `service inet`")
    i = data.index(b"service inet")
    bloco = data[i:i + 400]
    if b"EXIT" in bloco:
        return data, "ja' tinha EXIT"
    old = b"service inet\n{\n\tuid 0;\n};"
    new = (b"service inet\n{\n\tuid 0;\n"
           b"\t# S52 (2026-12-25): exit()/panic() de um servico SEF ->\n"
           b"\t# sef_exit -> sys_exit (pedido 53).  Sem EXIT o kernel nega.\n"
           b"\tsystem\n\t\tEXIT\t\t# 53\n\t;\n};")
    if data.count(old) != 1:
        raise SystemExit("etc/system.conf: bloco `service inet` diferente do "
                         "esperado (%d)" % data.count(old))
    return data.replace(old, new), "EXIT acrescentado a service inet"


def edit_driver_conf(name, data):
    if b"EXIT" in data:
        return data, "ja' tinha EXIT"
    lines = data.split(b"\n")
    for i, line in enumerate(lines):
        if b"DEVIO" in line:
            indent = line[:len(line) - len(line.lstrip())]
            extra = indent + b"EXIT\t\t# 53 (S52: exit()/panic() do SEF)"
            lines.insert(i + 1, extra)
            return b"\n".join(lines), "EXIT acrescentado"
    raise SystemExit("%s: linha DEVIO nao encontrada" % name)


def main():
    mfs = sys.argv[1] if len(sys.argv) > 1 else os.path.join(
        HERE, "tmp-s51", "chk.mfs")
    os.makedirs(OUT, exist_ok=True)
    f = open(mfs, "rb")
    sb = rr.read_super(f)
    raw = get(f, sb, "etc/system.conf")
    new, msg = edit_system_conf(raw)
    p = os.path.join(OUT, "system.conf")
    open(p, "wb").write(new)
    print("etc/system.conf: %s (%d -> %d bytes)" % (msg, len(raw), len(new)))
    for d in DRIVERS:
        path = "etc/system.conf.d/" + d
        raw = get(f, sb, path)
        new, msg = edit_driver_conf(d, raw)
        p = os.path.join(OUT, "system.conf.d." + d)
        open(p, "wb").write(new)
        print("%s: %s (%d -> %d bytes)" % (path, msg, len(raw), len(new)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
