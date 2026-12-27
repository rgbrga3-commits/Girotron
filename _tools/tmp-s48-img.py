#!/usr/bin/env python3
"""S48 (2026-12-24): instala o netinit do S48 e o rtl8169 novo na imagem.

O que entra na imagem entregavel:

1. etc/girotron-netinit (novo):
   - `mensagens_rede()` filtra o /var/log/messages (o printf dos drivers de
     rede chega la', provado no S48 com o e1000) e o `derrubar_driver` passa a
     mostrar o exit do `service down` e essas linhas;
   - `RESUMO:<cand>=OK|nao(up=N)` no fim do log (a sonda so' mostra os
     ultimos 1536 bytes do girotron-net.log).
2. service/rtl8169 (compilado no WSL, arvore non-PAE, ver
   _tools/tmp-s48-rtl8169-patch.py):
   - BAR0/BAR1 em I/O ou MMIO (vm_map_phys) em vez de "BAR0 I/O ou panic";
   - prints sempre activos: vid/did/bar0/bar1/irq, modo, modelo, MAC, DL_CONF;
   - SIGTERM deixa de chamar exit() (sys_exit e' NEGADO pelo kernel ->
     sef_exit ficava em `for(;;) {}`; era o "denied request 53" do S48).

Guarda a imagem anterior em .s48-bak.
"""
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
BASE = T / "downloads/girotron-15b-llama2-final-menu7-model.img"
BAK = T / "downloads/girotron-15b-llama2-final-menu7-model.img.s48-bak"
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
RTL = T / "tmp-s48/rtl8169"
TMP = T / "tmp-s48"
TMP.mkdir(exist_ok=True)
R1 = TMP / "img-root1.mfs"
R2 = TMP / "img-root2.mfs"
R3 = TMP / "img-root3.mfs"
NEW = TMP / "final-s48.img"


def run(step):
    print(">", " ".join(str(s) for s in step[1:4]))
    r = subprocess.run(step, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr, file=sys.stderr)
    return r.returncode


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def main():
    py = sys.executable
    for need in (NETINIT, RTL):
        if not need.exists():
            print("falta", need, file=sys.stderr)
            return 1
    if not BAK.exists():
        shutil.copy2(BASE, BAK)
        print("backup:", BAK, sha256(BAK))
    steps = [
        [py, str(T / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(R1)],
        [py, str(T / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(R1), "etc/girotron-netinit", str(NETINIT), str(R2)],
        [py, str(T / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(R2), "service/rtl8169", str(RTL), str(R3)],
        [py, str(T / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(R3), str(NEW)],
    ]
    for s in steps:
        if run(s) != 0:
            return 1
    shutil.copy2(NEW, BASE)
    print("netinit no repo:", NETINIT.stat().st_size, "bytes", sha256(NETINIT))
    print("rtl8169 novo   :", RTL.stat().st_size, "bytes", sha256(RTL))
    print("imagem entregavel actualizada:", BASE, BASE.stat().st_size,
          "bytes", sha256(BASE))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
