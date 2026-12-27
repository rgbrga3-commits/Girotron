"""Lista recursivamente a RAM-root (MFS v3) de uma imagem GiroTron.

Serve para saber exatamente o que a imagem leva: `/service`, `/usr/lib/drivers`,
`/etc/rc`, etc. Complementa o `Patch-GiroTron-RamRootFile.py`, que le/substitui
um ficheiro.

Uso:
    python3 _tools/List-GiroTron-RamRoot.py <root.mfs> [/prefixo ...]

Sem prefixos lista tudo; com prefixos (ex. `/service`, `driver`) filtra por
subcadeia no caminho.
"""

import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location(
    "girotron_mfs", os.path.join(HERE, "Patch-GiroTron-RamRootFile.py"))
mfs = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(mfs)

S_IFDIR = 0o040000


def walk(stream, super_block, inode, prefix, rows, depth):
    if depth > 6:
        return
    for ino, name in mfs.list_dir(stream, super_block, inode):
        child = mfs.read_inode(stream, super_block, ino)
        full = prefix + "/" + name
        is_dir = bool(child["mode"] & S_IFDIR)
        rows.append((full, "d" if is_dir else "-", child["size"], child["ino"]))
        if is_dir:
            walk(stream, super_block, child, full, rows, depth + 1)


def main(argv):
    if len(argv) < 2:
        print(__doc__)
        return 1
    target = argv[1]
    filters = argv[2:]
    with open(target, "rb") as stream:
        super_block = mfs.read_super(stream)
        rows = []
        walk(stream, super_block,
             mfs.read_inode(stream, super_block, mfs.ROOT_INO), "", rows, 0)
    for path, kind, size, ino in sorted(rows):
        if filters and not any(f in path for f in filters):
            continue
        print("{} {:>9} ino={:<5} {}".format(kind, size, ino, path))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv))
