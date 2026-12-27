#!/usr/bin/env python3
"""S59 (2026-12-26): driver Broadcom BCM5762 para o HP EliteDesk 705 G1.

Sonda do HP (26-12 14:32/14:34, imagem S58):

    girotron-pci-init.log: dev 27 3.0.0 14e4:1687 sub 103c:2215 cls 02/00/00
    rtl8169 (rasto):       probe: visivel devind=27 14e4:1687
                           probe: sem placa Realtek suportada (ver visiveis)
                           DL_CONF -> ENXIO (re_seen=0)

14e4:1687 = Broadcom BCM5762 (NetXtreme; 103c:2215 = HP).  Nao ha driver
Broadcom no MINIX, por isso esta imagem leva um driver NOVO:

    service/bcm5762   -- nucleo tg3 do iPXE (tg3_hw.c/tg3_phy.c, GPL2) +
                         ligacao libnetdriver (como o rtl8169), com o
                         tratamento do ASIC 5762 do tg3 da Linux 6.6
                         (GEN2_PRODID_ASICREV, 57765_PLUS, PHY 0x85803780)
                         -- ver _tools/tmp-s59-adapt.py e _tools/tmp-s59-build.sh
    etc/system.conf.d/bcm5762 -- `pci device 14e4:1687;` + `pci class 2/0;`
    etc/girotron-netinit      -- bcm5762 na lista cega (2.o), no rasto e na
                                 contagem de "sem placa" (DL_CONF ENXIO)

Uso: python tmp-s59-img.py [--build|--final]
"""
import shutil
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
ROOT = TOOLS.parent
BASE = TOOLS / "downloads/girotron-15b-llama2-final-menu7-model.img"
TMP = TOOLS / "tmp-s59"
TMP.mkdir(exist_ok=True)

OBJ = "/root/obj.i386-nonpae/minix/drivers/net/bcm5762/bcm5762"
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
CONF = TOOLS / "tmp-s59/src/bcm5762/bcm5762.conf"


def run(step):
    print(">", " ".join(str(s) for s in step[1:3]))
    result = subprocess.run(step, capture_output=True, text=True)
    if result.returncode != 0:
        print(result.stdout, result.stderr, file=sys.stderr)
    return result.returncode


def wsl_path(win_path):
    text = str(win_path).replace("\\", "/")
    return "/mnt/%s%s" % (text[0].lower(), text[2:])


def fetch_binary():
    local = TMP / "bin-bcm5762"
    if local.exists():
        local.unlink()
    result = subprocess.run(
        ["wsl", "-e", "bash", "-c", "cp %s %s" % (OBJ, wsl_path(local))],
        capture_output=True, text=True)
    if result.returncode != 0 or not local.exists():
        print("FALHA a copiar %s do WSL: %s %s" % (OBJ, result.returncode,
                                                   result.stderr))
        return 1
    print("binario: service/bcm5762", local.stat().st_size, "bytes")
    return 0


def build(out):
    py = sys.executable
    rr = str(TOOLS / "Patch-GiroTron-RamRootFile.py")
    mm = str(TOOLS / "Patch-GiroTron-MemoryModule.py")
    if fetch_binary() != 0:
        return 1
    for p in (NETINIT, CONF):
        if not p.exists():
            print("FALTA:", p)
            return 1
    r = [TMP / ("sroot%d.mfs" % i) for i in range(1, 5)]
    if run([py, mm, "--extract", str(BASE), str(r[0])]) != 0:
        return 1

    steps = [
        # 1. service/bcm5762 (novo)
        [py, rr, "--add", str(r[0]), "service/bcm5762",
         str(TMP / "bin-bcm5762"), str(r[1]), "755"],
        # 2. etc/system.conf.d/bcm5762 (novo)
        [py, rr, "--add", str(r[1]), "etc/system.conf.d/bcm5762",
         str(CONF), str(r[2]), "644"],
        # 3. etc/girotron-netinit (bcm5762 na lista, no rasto e no ENXIO)
        [py, rr, "--replace", str(r[2]), "etc/girotron-netinit",
         str(NETINIT), str(r[3])],
        [py, mm, "--replace", str(BASE), str(r[3]), str(out)],
    ]
    for step in steps:
        if run(step) != 0:
            return 1
    print("imagem:", out, out.stat().st_size, "bytes")
    return 0


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else "--build"
    if mode == "--build":
        return build(TMP / "final-s59.img")
    if mode == "--final":
        bak = BASE.with_suffix(".img.s58-bak")
        if not bak.exists():
            shutil.copy2(BASE, bak)
            print("copia de seguranca:", bak)
        out = TMP / "final-s59.img"
        if build(out) != 0:
            return 1
        shutil.copy2(out, BASE)
        print("entregavel substituida:", BASE)
        return 0
    print("uso: tmp-s59-img.py [--build|--final]")
    return 2


if __name__ == "__main__":
    raise SystemExit(main())
