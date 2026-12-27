#!/usr/bin/env python3
"""Lista um directorio da RAM-root (root.mfs) do GiroTron.

Uso:
    python3 _tools/tmp-list-ramroot.py <root.mfs> [caminho]
"""
import importlib.util
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent


def load_module():
    spec = importlib.util.spec_from_file_location(
        "rrf", str(HERE / "Patch-GiroTron-RamRootFile.py"))
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


def main():
    m = load_module()
    root = sys.argv[1]
    target = sys.argv[2] if len(sys.argv) > 2 else ""
    stream = open(root, "rb")
    super_block = m.read_super(stream)
    inode = m.resolve(stream, super_block, target)
    if inode is None:
        print("caminho nao encontrado:", target)
        return 1
    for entry in m.list_dir(stream, super_block, inode):
        print(entry)
    stream.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
