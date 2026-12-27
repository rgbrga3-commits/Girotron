#!/bin/sh
# Reaplica o menu (AUTO=OHCI, OHCI sem legacy) + monitor + FAT do modelo.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
MON=/root/obj.i386/sys/arch/i386/stand/boot/biosboot/boot_monitor
cd "$T"
[ -f downloads/girotron-15b-llama2-final.img ] || { echo "falta -final.img" >&2; exit 1; }
python3 tmp-strip-cr.py tmp-menu7-patch.py >/dev/null 2>&1 || true
rm -f downloads/girotron-15b-llama2-final-menu7.img \
      downloads/girotron-15b-llama2-final-menu7-BOOT.img \
      downloads/girotron-15b-llama2-final-menu7-model.img
echo "== menu 1..7 =="
python3 tmp-menu7-patch.py downloads/girotron-15b-llama2-final.img \
        downloads/girotron-15b-llama2-final-menu7.img
echo "== monitor (nextboot) =="
python3 replace_girotron_ramroot.py \
    --module-file "BOOT=$MON" --preserve-ramroot --preserve-boot-config \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7.img \
    downloads/girotron-15b-llama2-final-menu7-BOOT.img
echo "== FAT do modelo =="
sh Make-GiroTron-Llama2ModelFat.sh \
    downloads/girotron-15b-llama2-final-menu7-BOOT.img \
    downloads/girotron-15b-llama2-final-menu7-model.img
echo "== BOOT.CFG =="
python3 tmp-bootcfg.py downloads/girotron-15b-llama2-final-menu7-model.img
echo "== BOOT/monitor =="
python3 tmp-bootstr.py downloads/girotron-15b-llama2-final-menu7-model.img
sha256sum downloads/girotron-15b-llama2-final-menu7-model.img