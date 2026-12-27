#!/usr/bin/env python3
"""Lista e extrai ficheiros da parte cd9660 (ISO) de uma imagem GiroTron.

A imagem de arranque e uma ISO cd9660 com os modulos do sistema (BOOT, KERNEL,
MOD0x_*) na raiz. Este utilitario serve para inspecionar o que a imagem leva
sem arrancar o QEMU (por exemplo, confirmar qual kernel esta a correr).

Uso:
    python3 Extract-GiroTron-IsoFile.py --list <imagem>
    python3 Extract-GiroTron-IsoFile.py --extract <imagem> <nome> <saida>
"""

import struct
import sys
from pathlib import Path

ISO_BLOCK = 2048


def root_dir(handle):
    handle.seek(16 * ISO_BLOCK)
    pvd = handle.read(ISO_BLOCK)
    if pvd[0] != 1:
        raise ValueError("PVD cd9660 nao encontrado no setor 16")
    lba = struct.unpack_from("<I", pvd, 156 + 2)[0]
    size = struct.unpack_from("<I", pvd, 156 + 10)[0]
    handle.seek(lba * ISO_BLOCK)
    return handle.read(size)


def entries(image):
    with open(image, "rb") as handle:
        data = root_dir(handle)
    out = []
    index = 0
    while index < len(data):
        length = data[index]
        if length == 0:
            index = ((index // ISO_BLOCK) + 1) * ISO_BLOCK
            continue
        record = data[index:index + length]
        if record[32]:
            name = record[33:33 + record[32]].decode("latin-1")
            extent = struct.unpack_from("<I", record, 2)[0]
            size = struct.unpack_from("<I", record, 10)[0]
            out.append((name, extent, size))
        index += length
    return out


def extract(image, name, output):
    for entry_name, extent, size in entries(image):
        if entry_name.split(";")[0] == name.split(";")[0]:
            with open(image, "rb") as handle:
                handle.seek(extent * ISO_BLOCK)
                data = handle.read(size)
            Path(output).write_bytes(data)
            print("extraido: {} ({} bytes) -> {}".format(name, size, output))
            return 0
    raise SystemExit("nao existe na ISO: " + name)


def main(argv):
    if len(argv) >= 3 and argv[1] == "--list":
        for name, _extent, size in entries(argv[2]):
            print("{:>12}  {}".format(size, name))
        return 0
    if len(argv) == 5 and argv[1] == "--extract":
        return extract(argv[2], argv[3], argv[4])
    print(__doc__)
    return 2


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))