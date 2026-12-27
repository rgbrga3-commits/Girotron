#!/usr/bin/env python3
"""Forca o controlador USB a 'off' no BOOT.CFG da imagem (prioridade PS/2).

Troca `girotron_usb_controller=ohci` por `girotron_usb_controller=off ` (mesmo
numero de bytes, com um espaco final) nas linhas `menu=` do BOOT.CFG. Com
`off`, o usbd NAO toma nenhum controlador: o BIOS mantem a emulacao PS/2 do
teclado/rato e o desktop continua a receber entrada -- era o que faltava para a
interface nao ficar preta quando o QEMU oferece um controlador legado.

Como o comprimento do ficheiro nao muda, o registo do ISO9660 nao precisa de
ser reescrito.

Uso:
    python3 tmp_patch_bootcfg_off.py entrada.img saida.img
"""
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent / "_tools"))

import replace_girotron_ramroot as rr  # noqa: E402

OLD = b"girotron_usb_controller=ohci"
NEW = b"girotron_usb_controller=off "


def main():
    if len(sys.argv) != 3:
        raise SystemExit("uso: tmp_patch_bootcfg_off.py entrada.img saida.img")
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

    # Escreve a copia da imagem e substitui so o bloco do BOOT.CFG.
    output.write_bytes(source.read_bytes())
    with output.open("r+b") as disk:
        disk.seek(record["extent"] * rr.BLOCK_SIZE)
        disk.write(bytes(data))
    print("BOOT.CFG: {} ocorrencia(s) de {} -> {}".format(
        count, OLD.decode(), NEW.decode().strip()))
    print("imagem escrita: {}".format(output))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
