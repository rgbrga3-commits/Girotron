#!/bin/sh
# Instala o monitor de boot reconstruido (com nextboot) no modulo BOOT da
# imagem final, preservando a RAM-root e o BOOT.CFG (menu 1..7).
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=$T/downloads/girotron-15b-llama2-final-menu7-model.img
OUT=$T/downloads/girotron-15b-llama2-final-menu7-model-BOOT.img
MON=/root/obj.i386/sys/arch/i386/stand/boot/biosboot/boot_monitor
rm -f "$OUT"
cd "$T"
echo "== monitor =="
ls -l "$MON"
python3 replace_girotron_ramroot.py \
    --module-file "BOOT=$MON" \
    --preserve-ramroot \
    --preserve-boot-config \
    "$IMG" "$IMG" "$OUT"
echo "== resultado =="
ls -l "$OUT"
sha256sum "$OUT"
echo "== BOOT no resultado =="
python3 tmp-bootstr.py "$OUT"
echo "== MBR do resultado =="
python3 tmp-mbrdump.py "$OUT" | tail -3