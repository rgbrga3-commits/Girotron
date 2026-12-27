#!/usr/bin/env python3
"""S47 (2026-12-24): instala o netinit do S47 na imagem entregavel.

O que muda no netinit: o `up` do driver deixa de levar `-c` (RSS_COPY) e passa
a levar `-period 5HZ` (como o /etc/usr/rc do MINIX), a saida do `service` fica
no log, o tecto do `up` sobe para 12 s e um 124 (tecto) nao descarta o
candidato, e a prova do DL_CONF passa de 10 s para 15 s.

Mesmo efeito do passo `etc/girotron-netinit` do _tools/Make-Llama2Image.sh
(Patch-GiroTron-RamRootFile.py --replace + Patch-GiroTron-MemoryModule.py
--replace).  Guarda a imagem anterior em .s47-bak antes de trocar.
"""
import hashlib
import shutil
import subprocess
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
BASE = T / "downloads/girotron-15b-llama2-final-menu7-model.img"
BAK = T / "downloads/girotron-15b-llama2-final-menu7-model.img.s47-bak"
NETINIT = ROOT / "minix/releasetools/girotron-netinit.sh"
TMP = T / "tmp-s47"
TMP.mkdir(exist_ok=True)
R1 = TMP / "img-root1.mfs"
R2 = TMP / "img-root2.mfs"
NEW = TMP / "final-s47.img"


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
    if not BAK.exists():
        shutil.copy2(BASE, BAK)
        print("backup:", BAK, sha256(BAK))
    steps = [
        [py, str(T / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(R1)],
        [py, str(T / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(R1), "etc/girotron-netinit", str(NETINIT), str(R2)],
        [py, str(T / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(R2), str(NEW)],
    ]
    for s in steps:
        if run(s) != 0:
            return 1
    shutil.copy2(NEW, BASE)
    print("netinit no repo:", NETINIT.stat().st_size, "bytes", sha256(NETINIT))
    print("imagem entregavel actualizada:", BASE, BASE.stat().st_size,
          "bytes", sha256(BASE))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
