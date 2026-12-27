#!/bin/sh
# Linha 15b + correcoes de teclado e rato (HID/input) feitas para a interface.
# Base = imagem canonica 15b; sem PAE e sem AVX.
set -eu

PROJECT=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$PROJECT"

REFERENCE=$PROJECT/_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img
OUTPUT=$PROJECT/_tools/downloads/girotron-15b-kbd-mouse-fix.img

rm -f "$OUTPUT"

export GIROTRON_SMP=0
export GIROTRON_PAE=0
export GIROTRON_AVX=0
# 0 = substituir a RAM-root (onde vivem usbd/usb_hid/input) em vez de a preservar
export GIROTRON_PRESERVE_UIW_MODULES=0
# Arvore MINIX limpa (sem PAE) + toolchain da linha 15b.
export MINIX_SRC=/root/minix-pristine
export MINIX_OBJ=/root/obj.i386
export DESTDIR=/root/obj.i386/destdir.i386

echo "linha 15b + teclado/rato: SMP=1 PAE=0 AVX=0 preserve_uiw=0"
echo "reference=$REFERENCE"
echo "output=$OUTPUT"

sh "$PROJECT/_tools/Build-GiroTron-15b-UsbDrivers-Image.sh" "$OUTPUT" "$REFERENCE"