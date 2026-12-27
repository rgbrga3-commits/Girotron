#!/usr/bin/env python3
"""Mostra o BOOT.CFG de uma imagem GiroTron (entrada de menu do monitor).

O BOOT.CFG vive num bloco do ISO9660 identificado pelo seu registo de
diretorio; este utilitario imprime o registo e o conteudo cru, para se poder
ver exatamente onde estao as linhas `menu=` e a linha de arranque (`:`), que e
onde as opcoes de sysenv sao acrescentadas por Set-GiroTron-Boot-Options.py.

Uso:
    python3 _tools/Dump-GiroTron-BootConfig.py <imagem.img>
"""

import sys
from pathlib import Path

import replace_girotron_ramroot as rr


def main():
    if len(sys.argv) != 2:
        raise SystemExit("uso: Dump-GiroTron-BootConfig.py <imagem.img>")
    path = Path(sys.argv[1])
    if not path.is_file():
        raise SystemExit("nao encontrei a imagem: {}".format(path))

    with path.open("rb") as disk:
        volume = rr.read_volume(disk)
        record = rr.locate_boot_config(disk, volume)
        disk.seek(record["extent"] * rr.BLOCK_SIZE)
        data = disk.read(record["size"])

    print("record: {}".format(record))
    print("size  : {} bytes".format(len(data)))
    for index, line in enumerate(data.split(b"\n")):
        print("  {:3d}: {}".format(index, line))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
