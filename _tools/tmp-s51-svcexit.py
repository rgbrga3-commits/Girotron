#!/usr/bin/env python3
"""S51: o /bin/service da imagem conhece o nome EXIT no `system`?

Procura as cadeias do system_tab (KILL, EXIT, UMAP, IRQCTL, DEVIO...) no
/bin/service dentro de um .mfs extraido.  Uso: svc <mfs> <caminho>
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import importlib.util
spec = importlib.util.spec_from_file_location(
    "rrf", str(Path(__file__).resolve().parent / "Patch-GiroTron-RamRootFile.py"))
rrf = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rrf)


def main():
    mfs = sys.argv[1]
    path = sys.argv[2] if len(sys.argv) > 2 else "/bin/service"
    with open(mfs, "rb") as f:
        sb = rrf.read_super(f)
        blob = rrf.read_file(f, sb, rrf.resolve(f, sb, path))
    print(path, len(blob), "bytes")
    for word in (b"PRIVCTL", b"KILL", b"EXIT", b"UMAP", b"IRQCTL", b"DEVIO"):
        print("%-8s %s" % (word.decode(), word + b"\x00" in blob))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
