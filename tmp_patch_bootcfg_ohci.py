#!/usr/bin/env python3
"""Troca o controlador USB do menu 1 de 'on  ' (auto) para 'ohci' (forcado).

Mesmo numero de bytes (28 -> 28), por isso o registo ISO9660 nao muda.

Uso: python3 tmp_patch_bootcfg_ohci.py entrada.img saida.img
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "_tools"))

import replace_girotron_ramroot as rr  # noqa: E402

OLD = b"girotron_usb_controller=on  "
NEW = b"girotron_usb_controller=ohci"


def main():
    if len(sys.argv) != 3:
        raise SystemExit("uso: tmp_patch_bootcfg_ohci.py entrada.img saida.img")
    source = Path(sys.argv[1])
    output = Path(sys.argv[2])
    if len(OLD) != len(NEW):
        raise SystemExit("tamanhos diferentes")

    with source.open("rb") as disk:
        volume = rr.read_volume(disk)
        record = rr.locate_boot_config(disk, volume)
        disk.seek(record["extent"] * rr.BLOCK_SIZE)
        data = bytearray(disk.read(record["size"]))

    count = data.count(OLD)
    if count == 0:
        raise SystemExit("nao encontrei 'on' no BOOT.CFG")
    data = data.replace(OLD, NEW)

    output.write_bytes(source.read_bytes())
    with output.open("r+b") as disk:
        disk.seek(record["extent"] * rr.BLOCK_SIZE)
        disk.write(bytes(data))
    print("BOOT.CFG: {} -> {} ({} ocorrencia(s))".format(
        OLD.decode().strip(), NEW.decode().strip(), count))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())