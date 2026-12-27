#!/usr/bin/env python3
"""Troca o controlador USB do menu 1 para `on` (auto) no BOOT.CFG da imagem.

`girotron_usb_controller=on` nao e um nome de controlador: o usbd interpreta-o
como AUTO (xHCI e tomado por POLICY_ALWAYS; os legados ficam com o BIOS, o que
preserva a emulacao PS/2). `default=1` garante que arranca o menu 1 sem
depender de teclas.

A troca mantem o numero de bytes (com espacos finais), por isso o registo do
ISO9660 nao muda.

Uso:
    python3 tmp_patch_bootcfg_on.py entrada.img saida.img
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "_tools"))

import replace_girotron_ramroot as rr  # noqa: E402

OLD = b"girotron_usb_controller=ohci"
NEW = b"girotron_usb_controller=on  "


def main():
    if len(sys.argv) != 3:
        raise SystemExit("uso: tmp_patch_bootcfg_on.py entrada.img saida.img")
    source = Path(sys.argv[1])
    output = Path(sys.argv[2])
    if len(OLD) != len(NEW):
        raise SystemExit("tamanhos diferentes; o registo ISO teria de mudar")

    with source.open("rb") as disk:
        volume = rr.read_volume(disk)
        record = rr.locate_boot_config(disk, volume)
        disk.seek(record["extent"] * rr.BLOCK_SIZE)
        data = bytearray(disk.read(record["size"]))
        if len(data) != record["size"]:
            raise SystemExit("leitura curta do BOOT.CFG")

    count = data.count(OLD)
    if count == 0:
        raise SystemExit("nao encontrei {} no BOOT.CFG".format(OLD.decode()))
    data = data.replace(OLD, NEW)

    output.write_bytes(source.read_bytes())
    with output.open("r+b") as disk:
        disk.seek(record["extent"] * rr.BLOCK_SIZE)
        disk.write(bytes(data))
    print("BOOT.CFG: {} ocorrencia(s) de {} -> {}".format(
        count, OLD.decode(), NEW.decode().rstrip()))
    print("imagem escrita: {}".format(output))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())