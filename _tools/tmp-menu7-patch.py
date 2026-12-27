#!/usr/bin/env python3
"""Reescreve o menu do BOOT.CFG de uma imagem GiroTron: enumera 1..7 pela
posicao (sem o prefixo "N - " duplicado, que o monitor ja imprime) e acrescenta
a opcao 7 "Pular boot" (comando `nextboot`, INT 0x18).

O monitor (`showmenu()` em bootmenu.c) imprime "  %d. %s", pelo que o numero
vive na posicao da linha. As linhas de enchimento ("leave to appease
bootloader") pagam o espaco da nova entrada; o tamanho do registo ISO9660 e
atualizado (o layout do ISO nao se move).

Uso:
    python3 _tools/tmp-menu7-patch.py entrada.img saida.img
"""
import shutil
import sys
from pathlib import Path

import replace_girotron_ramroot as rr

MENU = (
    # Opcao 1 (corrigida 2026-12-20, relato 4): era `vesa on` -- o modo
    # automatico (EDID/safe) pode cair em 800x600/16 bpp e o framebuffer do
    # GiroTron recusa-o (o desktop fica em "aguardando framebuffer ... errno 22"
    # e a interface nao abre: ensaio S32). Passa a usar o MESMO modo fixo das
    # opcoes 2..5 (1024x768x32), que e' o que abre a interface; o controlador
    # USB continua a ser o "auto" (ehci+ohci). O modo escolhido no painel do
    # monitor (registo persistente no LBA 1) manda sobre esta linha.
    b"menu=GiroTron (VBE; HDC USB auto 0xDA):vesa 1024x768x32;multiboot /kernel rootdevname=imgrd console=console girotron_hdc=yes girotron_hdc_raw_device=auto-usb0 girotron_usb_experimental=yes girotron_usb_controller=ehci+ohci\n"
    b"menu=USB forcado UHCI (HDC USB auto 0xDA):vesa 1024x768x32;multiboot /kernel rootdevname=imgrd console=console girotron_hdc=yes girotron_hdc_raw_device=auto-usb0 girotron_usb_experimental=yes girotron_usb_controller=uhci+ohci\n"
    b"menu=USB forcado OHCI (HDC USB auto 0xDA):vesa 1024x768x32;multiboot /kernel rootdevname=imgrd console=console girotron_hdc=yes girotron_hdc_raw_device=auto-usb0 girotron_usb_experimental=yes girotron_usb_controller=ohci\n"
    b"menu=USB forcado EHCI (HDC USB auto 0xDA):vesa 1024x768x32;multiboot /kernel rootdevname=imgrd console=console girotron_hdc=yes girotron_hdc_raw_device=auto-usb0 girotron_usb_experimental=yes girotron_usb_controller=ehci+ohci\n"
    b"menu=USB forcado xHCI (HDC USB auto 0xDA):vesa 1024x768x32;multiboot /kernel rootdevname=imgrd console=console girotron_hdc=yes girotron_hdc_raw_device=auto-usb0 girotron_usb_experimental=yes girotron_usb_controller=xhci+ohci\n"
    b"menu=Shell MINIX (login; sem HDC/USB):multiboot /kernel rootdevname=imgrd console=console girotron_console_login=yes\n"
    b"menu=Pular boot (INT 0x18 -> proximo dispositivo):nextboot\n"
)


def main():
    src = Path(sys.argv[1])
    dst = Path(sys.argv[2])
    if src.resolve() == dst.resolve():
        raise SystemExit("recusa escrever na origem")

    shutil.copyfile(src, dst)
    with dst.open("r+b") as disk:
        volume = rr.read_volume(disk)
        record = rr.locate_boot_config(disk, volume)
        disk.seek(record["extent"] * rr.BLOCK_SIZE)
        data = bytes(disk.read(record["size"]))

        out = bytearray()
        inserted = False
        for line in data.splitlines(keepends=True):
            if line.startswith(b"menu="):
                if not inserted:
                    out += MENU
                    inserted = True
                continue
            if b"leave to appease bootloader" in line:
                continue
            out += line
        if not inserted:
            raise SystemExit("sem linhas menu= no BOOT.CFG")
        if len(out) > rr.BLOCK_SIZE:
            raise SystemExit("BOOT.CFG novo nao cabe num bloco: %d" % len(out))

        disk.seek(record["extent"] * rr.BLOCK_SIZE)
        disk.write(out)
        if len(out) != record["size"]:
            rec_abs = (record["directory_extent"] * rr.BLOCK_SIZE +
                       record["record_offset"])
            disk.seek(rec_abs)
            rec = bytearray(disk.read(record["record_length"]))
            rec[10:14] = len(out).to_bytes(4, "little")
            rec[14:18] = len(out).to_bytes(4, "big")
            disk.seek(rec_abs)
            disk.write(rec)
        print("novo BOOT.CFG: %d bytes (era %d)" % (len(out), record["size"]))

    print("saida:", dst)


if __name__ == "__main__":
    raise SystemExit(main())
