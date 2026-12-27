#!/usr/bin/env python3
"""S45 (2026-12-23): instala o rc.local com a "blindagem USB" na imagem.

Mesmo efeito do passo usr/etc/rc.local do _tools/Make-Llama2Image.sh
(Patch-GiroTron-RamRootFile.py --replace + Patch-GiroTron-MemoryModule.py
--replace), feito com o Python do Windows porque o WSL esteve avariado.
Guarda a imagem anterior em .s45a-bak antes de trocar.
"""
import shutil
import subprocess
import sys
from pathlib import Path

T = Path(__file__).resolve().parent
ROOT = T.parent
BASE = T / "downloads/girotron-15b-llama2-final-menu7-model.img"
BAK = T / "downloads/girotron-15b-llama2-final-menu7-model.img.s45a-bak"
RCLOCAL = ROOT / "minix/releasetools/girotron-15b-rc.local"
TMP = T / "tmp-s45"
TMP.mkdir(exist_ok=True)
R1 = TMP / "blind-root1.mfs"
R2 = TMP / "blind-root2.mfs"
NEW = TMP / "blind-final.img"


def run(step):
    print(">", " ".join(str(s) for s in step[1:4]))
    r = subprocess.run(step, capture_output=True, text=True)
    if r.returncode != 0:
        print(r.stdout, r.stderr, file=sys.stderr)
    return r.returncode


def main():
    py = sys.executable
    if not BAK.exists():
        shutil.copy2(BASE, BAK)
        print("backup:", BAK)
    steps = [
        [py, str(T / "Patch-GiroTron-MemoryModule.py"), "--extract",
         str(BASE), str(R1)],
        [py, str(T / "Patch-GiroTron-RamRootFile.py"), "--replace",
         str(R1), "usr/etc/rc.local", str(RCLOCAL), str(R2)],
        [py, str(T / "Patch-GiroTron-MemoryModule.py"), "--replace",
         str(BASE), str(R2), str(NEW)],
    ]
    for s in steps:
        if run(s) != 0:
            return 1
    shutil.copy2(NEW, BASE)
    print("imagem entregavel actualizada:", BASE, BASE.stat().st_size, "bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
