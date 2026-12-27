#!/usr/bin/env python3
"""S59: verifica o conteudo do ramroot da imagem de ensaio (final-s59.img).

Confere service/bcm5762 (sha256 do binario), etc/system.conf.d/bcm5762 e
as marcas bcm5762 no etc/girotron-netinit.
"""
import hashlib
import subprocess
import sys
from pathlib import Path

TOOLS = Path(__file__).resolve().parent.parent
TMP = TOOLS / "tmp-s59"
IMG = TMP / "final-s59.img"
ROOT = TMP / "v-s59-root.mfs"
PY = sys.executable
MM = str(TOOLS / "Patch-GiroTron-MemoryModule.py")
RR = str(TOOLS / "Patch-GiroTron-RamRootFile.py")


def run(args):
    r = subprocess.run(args, capture_output=True, text=True)
    if r.returncode != 0:
        print("FALHA:", " ".join(args[1:3]), r.stdout[-400:], r.stderr[-400:])
        return 1
    return 0


def dump(target, out):
    if run([PY, RR, "--dump", str(ROOT), target, str(out)]) != 0:
        return None
    return out.read_bytes()


def main():
    if run([PY, MM, "--extract", str(IMG), str(ROOT)]) != 0:
        return 1
    b = dump("service/bcm5762", TMP / "v-bcm5762")
    print("service/bcm5762:", len(b) if b else None,
          hashlib.sha256(b).hexdigest() if b else "")
    c = dump("etc/system.conf.d/bcm5762", TMP / "v-conf-bcm5762")
    print("etc/system.conf.d/bcm5762:", len(c) if c else None)
    if c:
        for line in c.decode("utf-8", "replace").splitlines():
            if "14e4" in line or "class" in line:
                print("   ", line.strip())
    n = dump("etc/girotron-netinit", TMP / "v-netinit")
    if n:
        t = n.decode("utf-8", "replace")
        print("etc/girotron-netinit:", len(n), "bytes")
        for pat in ("bcm5762", "girotron-bcm5762.log", "i/5"):
            print("   %-22s -> %d" % (pat, t.count(pat)))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
