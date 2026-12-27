#!/usr/bin/env python3
"""Verifica o que a imagem final leva: extrai a RAM-root do MOD06 e compara
com o ramroot de trabalho (tamanhos, modos e conteudo dos ficheiros do audio).

Uso:
    python3 Check-GiroTron-AudioImage.py <imagem.img> <ramroot-de-trabalho>
"""

import hashlib
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))


def load(name, path):
    spec = importlib.util.spec_from_file_location(name, path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


CHECK = ("service/hdaudio", "etc/system.conf.d/hdaudio", "usr/etc/rc.local")


def dump(module, path, target):
    with open(path, "rb") as stream:
        sb = module.read_super(stream)
        inode = module.resolve(stream, sb, target)
        data = module.read_file(stream, sb, inode)
        return inode, data


def main(argv):
    if len(argv) != 3:
        print(__doc__)
        return 2
    image, work = argv[1], argv[2]

    extract = load("ex", os.path.join(HERE, "Extract-GiroTron-RamRoot.py"))
    saved = sys.argv
    sys.argv = [saved[0], image, "/tmp/check-image-root.mfs"]
    try:
        extract.main()
    finally:
        sys.argv = saved
    module = load("mfs", os.path.join(HERE, "Patch-GiroTron-RamRootFile.py"))
    checked = "/tmp/check-image-root.mfs"

    for path in CHECK:
        try:
            inode_img, data_img = dump(module, checked, path)
        except Exception as error:                       # noqa: BLE001
            print("{:<28} NAO EXISTE na imagem ({})".format(path, error))
            continue
        inode_ref, data_ref = dump(module, work, path)
        same = data_img == data_ref
        print("{:<28} imagem: inode {} modo 0o{:o} {} bytes | "
              "trabalho: inode {} modo 0o{:o} {} bytes | igual={}".format(
                  path, inode_img["ino"], inode_img["mode"], len(data_img),
                  inode_ref["ino"], inode_ref["mode"], len(data_ref), same))
        if not same:
            print("   sha imagem  :", hashlib.sha256(data_img).hexdigest()[:16])
            print("   sha trabalho:", hashlib.sha256(data_ref).hexdigest()[:16])
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))