#!/usr/bin/env python3
"""S58 (2026-12-26): a placa de rede do HP nao chegava ao rtl8169.

Sonda do HP (26-12 10:24/10:25, imagem S57):

  girotron-net.log / rasto do rtl8169
      driver=rtl8169 anunciou-se (exit=0)
      DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
      rtl8169: probe: pci_first_dev sem dispositivo
      rtl8169: DL_CONF -> ENXIO (re_seen=0)
      e1000(196646): panic: sys_irqsetpolicy failed: -1
      virtio_net(196654): panic: virtio-net: No device found
      SEM-DRIVER: sem inventario PCI (procfs nao montado); a lista cega nao
                  validou nenhum driver
      RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0)
              virtio_net=nao(dl=0)

  girotron-pci-init.log (ultimos 2048 B): 4 buses varridos, 28 dispositivos
  (`record_irq_begin=27`, o ultimo em bus=3 com IRQ 19 pela ACPI),
  `pci_intel_init=0`, `init_complete=0` -- SEM um unico vid:did e SEM o ACL
  com que o PCI respondeu ao driver (o ficheiro era `probe_bus_slot` x 1024).

Esta imagem leva:

  1. `service/pci` novo (GT-S58, _tools/tmp-s58-pci-patch.py):
       - `pci_trace()` grava `dev <ind> <bus>.<dev>.<func> <vid>:<did> sub ...
         cls b/s/i`, `acl ...` (o ACL que o RS registou), `first_dev ...`,
         `reserve ...`, `bridge_*`/`complete_bridge` no girotron-pci-init.log;
       - SAI o rasto por slot (1024 linhas) que tapava a parte util;
       - `complete_bridges()` passa a habilitar a ponte e a VARRER o bus que
         ele proprio numerou (antes ficava com numero e sem dispositivos: um
         NIC atras de uma ponte com Secondary Bus Number a 0 nunca era visto).
  2. `service/rtl8169` novo (GT-S58, _tools/tmp-s58-rtl8169-patch.py): percorre
     os dispositivos visiveis e aceita so' Realtek (10ec:*, menos 8139) e as
     marcas do ACL antigo; grava `probe: visivel devind=N vvvv:dddd`; trunca o
     rasto em cada arranque (o netinit le `DL_CONF -> ENXIO` de imediato).
  3. `service/e1000` + `service/virtio_net` novos (GT-S58,
     _tools/tmp-s58-netdrv-patch.py): sem placa respondem DL_CONF ENXIO em vez
     de `panic` (`sys_irqsetpolicy failed: -1` / `No device found`).
  4. `etc/system.conf.d/rtl8169`: `pci class 2/0;` (Ethernet, qualquer ID) --
     o filtro da placa passa a ser o driver, nao a lista de 10 IDs.
  5. `etc/girotron-netinit` novo (GT-S58): `conta_sem_placa()` -- com o driver
     a dizer ENXIO sai-se do `hostaddr` em segundos (nao nos 20 s do tecto);
     `rasto_pci()` -- o essencial do rasto do PCI vai para o fim do
     girotron-net.log (placas cls 02/, pontes, ACL, first_dev).

Uso: python tmp-s58-img.py [--build|--final]
"""
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
TMP = TOOLS / "tmp-s58"
TMP.mkdir(exist_ok=True)

OBJ = "/root/obj.i386-nonpae/minix/drivers"
BINS = {
    "service/pci": OBJ + "/bus/pci/pci",
    "service/rtl8169": OBJ + "/net/rtl8169/rtl8169",
    "service/e1000": OBJ + "/net/e1000/e1000",
    "service/virtio_net": OBJ + "/net/virtio_net/virtio_net",
}
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"

CONF_OLD = "        pci device      1737:1032;\n        ipc\n"
CONF_NEW = ("        pci device      1737:1032;\n"
            "        pci class       2/0;\t# GT-S58: Ethernet (qualquer ID);"
            " o driver filtra 10ec:*\n"
            "        ipc\n")


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def wsl_path(win_path):
    text = str(win_path).replace("\\", "/")
    return "/mnt/%s%s" % (text[0].lower(), text[2:])


def fetch_binaries():
    for name, remote in BINS.items():
        local = TMP / ("bin-" + name.split("/")[1])
        if local.exists():
            local.unlink()
        result = subprocess.run(
            ["wsl", "-e", "bash", "-c", "cp %s %s" % (remote, wsl_path(local))],
            capture_output=True, text=True)
        if result.returncode != 0 or not local.exists():
            print("FALHA a copiar %s do WSL: %s %s" % (remote,
                  result.returncode, result.stderr))
            return 1
        print("binario:", name, local.stat().st_size, "bytes")
    return 0


def build(out):
    py = sys.executable
    rr = str(TOOLS / "Patch-GiroTron-RamRootFile.py")
    mm = str(TOOLS / "Patch-GiroTron-MemoryModule.py")
    if fetch_binaries() != 0:
        return 1
    if not NETINIT.exists():
        print("FALTA:", NETINIT)
        return 1
    r = [TMP / ("sroot%d.mfs" % i) for i in range(1, 8)]
    if run([py, mm, "--extract", str(BASE), str(r[0])]) != 0:
        return 1

    # 1. etc/system.conf.d/rtl8169: + pci class 2/0
    conf_dump = TMP / "rtl8169.conf.dump"
    if run([py, rr, "--dump", str(r[0]), "etc/system.conf.d/rtl8169",
            str(conf_dump)]) != 0:
        return 1
    text = conf_dump.read_bytes().decode("utf-8").replace("\r\n", "\n")
    n = text.count(CONF_OLD)
    if n != 1:
        print("FALHA: esperava 1 bloco 'pci device 1737:1032 / ipc', achei %d"
              % n)
        return 1
    conf_new = TMP / "rtl8169.conf.s58"
    conf_new.write_bytes(text.replace(CONF_OLD, CONF_NEW).encode("utf-8"))
    print("system.conf.d/rtl8169: += pci class 2/0")

    steps = [
        [py, rr, "--replace", str(r[0]), "etc/system.conf.d/rtl8169",
         str(conf_new), str(r[1])],
        [py, rr, "--replace", str(r[1]), "service/pci",
         str(TMP / "bin-pci"), str(r[2])],
        [py, rr, "--replace", str(r[2]), "service/rtl8169",
         str(TMP / "bin-rtl8169"), str(r[3])],
        [py, rr, "--replace", str(r[3]), "service/e1000",
         str(TMP / "bin-e1000"), str(r[4])],
        [py, rr, "--replace", str(r[4]), "service/virtio_net",
         str(TMP / "bin-virtio_net"), str(r[5])],
        [py, rr, "--replace", str(r[5]), "etc/girotron-netinit",
         str(NETINIT), str(r[6])],
        [py, mm, "--replace", str(BASE), str(r[6]), str(out)],
    ]
    for step in steps:
        if run(step) != 0:
            return 1
    print("imagem:", out, out.stat().st_size, "bytes")
    return 0


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "--build"
    if mode == "--build":
        return build(TMP / "final-s58.img")
    if mode == "--final":
        bak = BASE.with_suffix(".img.s57-bak")
        if not bak.exists():
            shutil.copy2(BASE, bak)
            print("copia de seguranca:", bak)
        out = TMP / "final-s58.img"
        if build(out) != 0:
            return 1
        shutil.copy2(out, BASE)
        print("entregavel substituida:", BASE)
        return 0
    print("uso: tmp-s58-img.py [--build|--final]")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
