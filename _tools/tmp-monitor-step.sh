#!/bin/sh
# Instala o monitor (nextboot) na imagem SEM a FAT (3 particoes), passo que
# tem de vir ANTES do Make-GiroTron-Llama2ModelFat.sh.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
MON=/root/obj.i386/sys/arch/i386/stand/boot/biosboot/boot_monitor
cd "$T"
rm -f downloads/girotron-15b-llama2-final-menu7-BOOT.img
python3 replace_girotron_ramroot.py \
    --module-file "BOOT=$MON" \
    --preserve-ramroot \
    --preserve-boot-config \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7-BOOT.img
echo "== resultado =="
ls -l downloads/girotron-15b-llama2-final-menu7-BOOT.img
sha256sum downloads/girotron-15b-llama2-final-menu7-BOOT.img
python3 tmp-bootstr.py downloads/girotron-15b-llama2-final-menu7-BOOT.img
python3 tmp-mbrdump.py downloads/girotron-15b-llama2-final-menu7-BOOT.img | tail -4