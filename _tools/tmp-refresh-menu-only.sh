#!/bin/sh
# Reaplica SO a camada de menu (+BOOT+FAT) sobre a imagem ja construida.
# Nao recompila desktop/input/usbd nem toca no rc.local.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1

SRC=downloads/girotron-15b-llama2-final.img
[ -f "$SRC" ] || { echo "falta $SRC (corre tmp-make-deliverable.sh primeiro)" >&2; exit 1; }

echo "== menu 1..7 (opcao 1 com legacy=1) =="
rm -f downloads/girotron-15b-llama2-final-menu7.img
python3 tmp-menu7-patch.py "$SRC" downloads/girotron-15b-llama2-final-menu7.img

echo "== monitor BOOT (97916, nextboot) =="
MON=/root/obj.i386/sys/arch/i386/stand/boot/biosboot/boot_monitor
rm -f downloads/girotron-15b-llama2-final-menu7-BOOT.img
python3 replace_girotron_ramroot.py \
    --module-file "BOOT=$MON" \
    --preserve-ramroot \
    --preserve-boot-config \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7-BOOT.img

echo "== modelo na FAT =="
sh "$T/Make-GiroTron-Llama2ModelFat.sh" \
    "$T/downloads/girotron-15b-llama2-final-menu7-BOOT.img" \
    "$T/downloads/girotron-15b-llama2-final-menu7-model.img"

echo "== verificacao rapida =="
python3 tmp-bootcfg.py downloads/girotron-15b-llama2-final-menu7-model.img
sha256sum downloads/girotron-15b-llama2-final-menu7-model.img
echo "== FIM =="
