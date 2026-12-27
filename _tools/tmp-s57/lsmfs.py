#!/usr/bin/env python3
"""S57: lista directorios de uma RAM-root MFS (leitura).

Uso: python lsmfs.py <root.mfs> <dir> [<dir> ...]
"""
import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location(
    "rr", str(HERE.parent / "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    f = open(sys.argv[1], "rb")
    sb = rr.read_super(f)
    for d in sys.argv[2:]:
        try:
            inode = rr.resolve(f, sb, d)
        except Exception as e:
            print("== %s: %s" % (d, e))
            continue
        nomes = sorted(n for _, n in rr.list_dir(f, sb, inode))
        print("== %s (%d):" % (d, len(nomes)))
        print("   " + " ".join(nomes))
    f.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
