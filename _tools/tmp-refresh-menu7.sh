#!/bin/sh
# Reaplica o menu 1..7 corrigido (entrada 1 = ehci+ohci + girotron_usb_legacy=1)
# e reinjeta o modelo na FAT, sobre a imagem final ja montada.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T"
rm -f downloads/girotron-15b-llama2-final-menu7.img \
      downloads/girotron-15b-llama2-final-menu7-model.img
python3 tmp-menu7-patch.py downloads/girotron-15b-llama2-final.img \
        downloads/girotron-15b-llama2-final-menu7.img
sh Make-GiroTron-Llama2ModelFat.sh \
        downloads/girotron-15b-llama2-final-menu7.img \
        downloads/girotron-15b-llama2-final-menu7-model.img
echo "=== BOOT.CFG ==="
python3 tmp-bootcfg.py downloads/girotron-15b-llama2-final-menu7-model.img
sha256sum downloads/girotron-15b-llama2-final-menu7-model.img
