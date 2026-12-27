#!/usr/bin/env python3
"""Diagnostico do modo --add do Patch-GiroTron-RamRootFile.py.

Mostra o estado do diretorio alvo (tamanho, zonas, entradas) e se a inode
nova ficou marcada no imap, para perceber porque a entrada nao aparece.

Uso:
    python3 Debug-GiroTron-RamRootAdd.py <root.mfs> <caminho-no-ramroot>
"""

import importlib.util
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
_spec = importlib.util.spec_from_file_location(
    "girotron_mfs", os.path.join(HERE, "Patch-GiroTron-RamRootFile.py"))
mfs = importlib.util.module_from_spec(_spec)
_spec.loader.exec_module(mfs)


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2
    root, target = argv[1], argv[2].strip("/")
    directory = target.rsplit("/", 1)[0] if "/" in target else ""

    with open(root, "rb") as stream:
        sb = mfs.read_super(stream)
        parent = mfs.resolve(stream, sb, directory) if directory else \
            mfs.read_inode(stream, sb, mfs.ROOT_INO)
        print("diretorio {}: inode {} modo 0o{:o} tamanho {} zonas {}".format(
            "/" + directory, parent["ino"], parent["mode"], parent["size"],
            [z for z in parent["zones"] if z]))
        blocks = (parent["size"] + mfs.BLOCK - 1) // mfs.BLOCK
        for index in range(blocks):
            zone = parent["zones"][index]
            stream.seek(zone * mfs.BLOCK)
            data = stream.read(mfs.BLOCK)
            print(" bloco {} (zona {}):".format(index, zone))
            for offset in range(0, mfs.BLOCK, mfs.DIRENT_SIZE):
                ino = struct.unpack_from("<I", data, offset)[0]
                name = data[offset + 4:offset + mfs.DIRENT_SIZE].split(
                    b"\0", 1)[0]
                if ino or name:
                    print("   {:>10}  {!r}".format(ino, name.decode("latin-1")))
        print("entradas listadas:", [n for _i, n in
                                     mfs.list_dir(stream, sb, parent)])

        # Inodes marcados no imap.
        inodes = mfs.InodeAllocator(stream, sb)
        used = [ino for ino in range(1, sb["ninodes"] + 1)
                if inodes.bitmap[(ino - 1) >> 3] & (1 << ((ino - 1) & 7))]
        print("imap: {} inodes usados (primeiro {}, ultimo {})".format(
            len(used), used[0] if used else "-", used[-1] if used else "-"))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))