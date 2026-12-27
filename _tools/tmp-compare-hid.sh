#!/bin/sh
# Compara o arranque USB/HID de dois ensaios (base2 = imagem de base, nsC = imagem
# sem varrimento USB). O que interessa: se o usb_hid reconheceu teclado e rato e
# se o servico de entrada os configurou.
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results || exit 1
for NAME in "$@"; do
    echo "===== $NAME"
    grep -a -i -e 'usb_hid' -e 'kbd' -e 'input server' -e 'mousemux' \
        "$NAME.serial.log" | head -14
    echo "-- usb_storage / devmand:"
    grep -a -e 'usb_storage' -e 'DEVICE: ' -e 'block:' "$NAME.serial.log" | head -8
done
echo FIM-COMPARA