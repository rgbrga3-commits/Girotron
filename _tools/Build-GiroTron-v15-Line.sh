#!/bin/sh
# Constroi a linha v15: base 15b canonica + PAE da v106 + as ultimas correcoes
# USB do projeto (o wrapper sincroniza ohci.c/hcd.c/usbd_i386.c/usb_hid/... na
# arvore MINIX antes de reconstruir).
set -eu

PROJECT=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
cd "$PROJECT"

REFERENCE=$PROJECT/_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img
OUTPUT=$PROJECT/_tools/downloads/girotron-pae-v15-15b-usb.img

rm -f "$OUTPUT"

export GIROTRON_PAE=1
export GIROTRON_SMP=0
export MINIX_SRC=/root/minix-src
export MINIX_OBJ=/root/minix-src/obj
export DESTDIR=/root/minix-src/obj/destdir.girotron

echo "linha v15: PAE=1 SMP=0"
echo "reference=$REFERENCE"
echo "output=$OUTPUT"

sh "$PROJECT/_tools/Build-GiroTron-15b-UsbDrivers-Image.sh" "$OUTPUT" "$REFERENCE"