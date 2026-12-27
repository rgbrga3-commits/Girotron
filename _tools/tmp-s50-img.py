#!/usr/bin/env python3
"""S50 (2026-12-24): a imagem -- o `inet` que nao subia no HP + os drivers.

O que entra na imagem entregavel (`downloads/girotron-15b-llama2-final-menu7-model.img`):

1. `etc/girotron-netinit` (S50, `_tools/tmp-s50-netinit-patch.py`):
   - `inet_apontar`: `service up /service/inet -dev /dev/ip` **sem `-c`**
     (RSS_COPY) e ate' **3 tentativas** com 1 s; 16 (EBUSY) = ja' corre;
   - `bounded`: sai logo quando o filho morreu sem status (`kill -0`) com
     **125** em vez de esperar o tecto todo (8 s) e de mandar SIGKILL a um pid
     ja' morto; o 125 nao dispara a 2.a tentativa com `-c`;
   - `tentar_candidato` / `candidato_com_repeticao`: o veredicto diz QUAL o
     passo que falhou (`up`/`inet`/`dl`) e, se foi o `inet`, repete o mesmo
     candidato uma vez.
   Motivo: `x:/sonda-1.md` (HP, 2026-12-24 18:46, depois do `rede`):
     `/service/inet: Invalid argument` / `/bin/service: couldn't get stat binary`
     (`stat` do proprio `service` -> EINVAL do VFS: `servers/vfs/utility.c`
     `fetch_name` converte qualquer falha do `sys_datacopy_wrapper` em EINVAL)
     e `cannot create /tmp/girotron-bounded.864: error 22`.  Como o `inet` nao
     subia, o `dl_conf_probe` nunca corria e o log culpava o driver.

2. `service/e1000`, `service/rtl8139`, `service/virtio_net` (compilados no WSL,
   arvore non-PAE, `_tools/tmp-s50-drivers-patch.py`, marca GT-S50): o
   `sef_cb_signal_handler` deixa de chamar `exit()` (igual ao `rtl8169` do
   S48).  O `exit()` de um servico SEF e' NEGADO pelo kernel
   ("SYSTEM: denied request 53" = SYS_EXIT) -> `sef_exit()` fica em
   `for(;;) {}` na prioridade do driver ~2 s ate' o RS mandar SIGKILL -- e'
   o `loop_max_ms=3066 loop_lentas=6` da sonda-1 (antes do `rede`: 266, 0).

Guarda a imagem anterior em `.img.s50-bak`.
"""
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
BASE = T / "downloads/girotron-15b-llama2-final-menu7-model.img"
BAK = T / "downloads/girotron-15b-llama2-final-menu7-model.img.s50-bak"
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
TMP = T / "tmp-s50"
DRIVERS = {
    "service/e1000": TMP / "e1000",
    "service/rtl8139": TMP / "rtl8139",
    "service/virtio_net": TMP / "virtio_net",
}
R1 = TMP / "img-root1.mfs"
R2 = TMP / "img-root2.mfs"
R3 = TMP / "img-root3.mfs"
R4 = TMP / "img-root4.mfs"
R5 = TMP / "img-root5.mfs"
NEW = TMP / "final-s50.img"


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
    for need in [NETINIT] + list(DRIVERS.values()):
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
         str(R2), "service/e1000", str(DRIVERS["service/e1000"]), str(R3)],
        [py, str(T / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(R3), "service/rtl8139", str(DRIVERS["service/rtl8139"]), str(R4)],
        [py, str(T / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(R4), "service/virtio_net",
         str(DRIVERS["service/virtio_net"]), str(R5)],
        [py, str(T / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(R5), str(NEW)],
    ]
    for s in steps:
        if run(s) != 0:
            return 1
    shutil.copy2(NEW, BASE)
    print("netinit      :", NETINIT.stat().st_size, "bytes", sha256(NETINIT))
    for name, path in DRIVERS.items():
        print("%-13s: %d bytes %s" % (name, path.stat().st_size, sha256(path)))
    print("imagem entregavel actualizada:", BASE, BASE.stat().st_size,
          "bytes", sha256(BASE))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
