#!/usr/bin/env python3
"""S56 (2026-12-25): imagem com o diagnostico e as correccoes da rede no HP.

Sonda do HP (25-12 16:49, imagem S54F): `net` = SEM-DRIVER,
`RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0)
virtio_net=nao(dl=0)` e "mensagens dos drivers (via /var/log/messages)" VAZIO.

O que entra nesta imagem:
  1. `service/rtl8169` novo (GT-S56, _tools/tmp-s56-rtl8169-patch.py): o driver
     escreve os marcos em /var/run/girotron-rtl8169.log (init, anuncio,
     DL_CONF recebido, probe vid/did/BARs, I/O ou MMIO, reset, TCR/modelo,
     MAC, DL_CONF OK/ENXIO).  No HP nao ha /var/log/messages para os ver.
  2. `etc/system.conf.d/rtl8169`: `ipc ... vfs` (o driver passa a poder abrir
     o ficheiro do rasto).
  3. `etc/girotron-netinit` novo (GT-S56): `repor_log` (sobe /service/log +
     /usr/bin/syslogd se faltar o /var/log/messages), `mensagens_rede` diz
     quando o ficheiro falta e aceita as maiusculas dos drivers e as linhas do
     inet, `rasto_driver` no fim do log, 16 (EBUSY) do inet passa a derrubar e
     subir outra vez (o inet so' le o /etc/inet.conf no arranque) e a prova do
     DL_CONF passa de 15 s para 20 s.
  4. `usr/etc/rc.local` (GT-S56): o `wait` do worker do boot-log USB passa a
     espera limitada (60 s) -- no HP ficava 20 min e prendia o /usr/etc/rc
     antes do `up log -dev /dev/klog` e do `daemonize syslogd`.

Uso: python tmp-s56-img.py [--final]
"""
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
TMP = TOOLS / "tmp-s56"
TMP.mkdir(exist_ok=True)

RTL_NEW = TMP / "rtl8169-s56"
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
RC_LOCAL = ROOT / "minix/releasetools/girotron-15b-rc.local"

CONF_OLD = "                SYSTEM pm rs log tty ds vm\n"
CONF_NEW = ("                SYSTEM pm rs log tty ds vm vfs"
            "\t# GT-S56: vfs para o rasto em /var/run/girotron-rtl8169.log\n")
# GT-S56: o driver corria com uid 12 e o open() do rasto dava EACCES (13) --
# medido no ensaio S56 (serial: "rasto: open /var/run/girotron-rtl8169.log
# falhou (errno=13 uid=12)").  Com `uid 0;` o rasto passa a ser criado.
UID_OLD = "        type net;\n        descr \"Realtek 8169 based card\";\n"
UID_NEW = ("        type net;\n"
           "        uid     0;\t\t# GT-S56: sem isto o driver corre com uid 12\n"
           "        \t\t\t\t# e o rasto em /var/run da' EACCES (13)\n"
           "        descr \"Realtek 8169 based card\";\n")


def run(step):
    print(">", " ".join(str(s) for s in step[1:4]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def build(out):
    py = sys.executable
    rr = str(TOOLS / "Patch-GiroTron-RamRootFile.py")
    mm = str(TOOLS / "Patch-GiroTron-MemoryModule.py")
    for needed in (RTL_NEW, NETINIT, RC_LOCAL):
        if not needed.exists():
            print("FALTA:", needed)
            return 1
    r = [TMP / ("sroot%d.mfs" % i) for i in range(1, 6)]
    if run([py, mm, "--extract", str(BASE), str(r[0])]) != 0:
        return 1
    # 1. /etc/system.conf.d/rtl8169: + vfs no ipc
    conf_dump = TMP / "rtl8169.conf.dump"
    if run([py, rr, "--dump", str(r[0]), "etc/system.conf.d/rtl8169",
            str(conf_dump)]) != 0:
        return 1
    text = conf_dump.read_bytes().decode("utf-8").replace("\r\n", "\n")
    n = text.count(CONF_OLD)
    if n != 1:
        print("FALHA: esperava 1 bloco ipc no rtl8169.conf, achei %d" % n)
        return 1
    m = text.count(UID_OLD)
    if m != 1:
        print("FALHA: esperava 1 bloco type/descr no rtl8169.conf, achei %d" % m)
        return 1
    text = text.replace(UID_OLD, UID_NEW)
    conf_new = TMP / "rtl8169.conf.s56"
    conf_new.write_bytes(text.replace(CONF_OLD, CONF_NEW).encode("utf-8"))
    print("system.conf.d/rtl8169: ipc += vfs; uid 0")
    steps = [
        [py, rr, "--replace", str(r[0]), "etc/system.conf.d/rtl8169",
         str(conf_new), str(r[1])],
        [py, rr, "--replace", str(r[1]), "service/rtl8169",
         str(RTL_NEW), str(r[2])],
        [py, rr, "--replace", str(r[2]), "etc/girotron-netinit",
         str(NETINIT), str(r[3])],
        [py, rr, "--replace", str(r[3]), "usr/etc/rc.local",
         str(RC_LOCAL), str(r[4])],
        [py, mm, "--replace", str(BASE), str(r[4]), str(out)],
    ]
    for step in steps:
        if run(step) != 0:
            return 1
    print("imagem:", out, out.stat().st_size, "bytes")
    return 0


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "--build"
    if mode == "--build":
        return build(TMP / "final-s56.img")
    if mode == "--final":
        bak = BASE.with_suffix(".img.s55-bak")
        if not bak.exists():
            shutil.copy2(BASE, bak)
            print("copia de seguranca:", bak)
        out = TMP / "final-s56.img"
        if build(out) != 0:
            return 1
        shutil.copy2(out, BASE)
        print("entregavel substituida:", BASE)
        return 0
    print("uso: tmp-s56-img.py [--build|--final]")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
