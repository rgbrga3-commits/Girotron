#!/usr/bin/env python3
"""S51 (2026-12-25): a imagem -- os dois pontos que ficaram abertos do S50.

O que entra na imagem entregavel (`downloads/girotron-15b-llama2-final-menu7-model.img`):

1. `etc/girotron-netinit` (S51, `_tools/tmp-s51-netinit-patch.py`): nova
   funcao `repor_devmand`, chamada antes do 1.o candidato de driver:
     * o `devmand` NAO e' um servico do `service` -- e' o rc.local que o lanca
       (`/bin/sh /etc/girotron-devmand-run &`, rc.local:1254); o supervisor faz
       wait(), escreve /var/run/girotron-devmand.status e SAI;
     * se `/var/run/devmand.pid` ja' nao existe (matou-o o mesmo EINVAL do VFS
       que derruba o `inet`: no HP, 18:45:35, `could not open event file
       /sys/events`), o netinit relanca-o UMA vez, e so' se o `/sys/events`
       for legivel -- e registra `devmand vivo` / `devmand reposto (pid=N)` /
       `devmand NAO reposto` / `reposicao adiada`;
     * e' o remedeio do teclado/rato USB depois do `rede` no HP.

2. `service/inet` (compilado no WSL, arvore non-PAE, `_tools/tmp-s51-inet-patch.py`,
   marca GT-S51): `inet` e' um servico SEF e nao instalava handler de sinal ->
   o SIGTERM do `service down inet` (netinit, `derrubar_driver`) caia no
   handler por omissao do SEF -> `sef_exit(1)` -> `sys_exit()` NEGADO pelo
   kernel -> "SYSTEM: denied request 53" + `for(;;) {}` ~2 s.  Agora
   `sef_setcb_signal_handler(inet_cb_signal_handler)` so' registra e volta;
   o RS manda SIGKILL ~2 s depois (`servers/rs/request.c: r_stop_tm >
   2*RS_DELTA_T -> crash_service`) -- igual aos drivers (GT-S48/GT-S50).

Guarda a imagem anterior em `.img.s51-bak`.
"""
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
BASE = T / "downloads/girotron-15b-llama2-final-menu7-model.img"
BAK = T / "downloads/girotron-15b-llama2-final-menu7-model.img.s51-bak"
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
TMP = T / "tmp-s51"
INET = TMP / "inet"
R1 = TMP / "img-root1.mfs"
R2 = TMP / "img-root2.mfs"
R3 = TMP / "img-root3.mfs"
NEW = TMP / "final-s51.img"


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
    for need in [NETINIT, INET]:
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
         str(R2), "service/inet", str(INET), str(R3)],
        [py, str(T / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(R3), str(NEW)],
    ]
    for s in steps:
        if run(s) != 0:
            return 1
    shutil.copy2(NEW, BASE)
    print("netinit     :", NETINIT.stat().st_size, "bytes", sha256(NETINIT))
    print("service/inet:", INET.stat().st_size, "bytes", sha256(INET))
    print("imagem entregavel actualizada:", BASE, BASE.stat().st_size,
          "bytes", sha256(BASE))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
