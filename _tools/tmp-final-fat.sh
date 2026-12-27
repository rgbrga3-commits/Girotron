#!/bin/sh
# Fecha a entrega: FAT do modelo sobre a imagem que ja' tem o monitor (nextboot).
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T"
rm -f downloads/girotron-15b-llama2-final-menu7-model.img
sh Make-GiroTron-Llama2ModelFat.sh \
    downloads/girotron-15b-llama2-final-menu7-BOOT.img \
    downloads/girotron-15b-llama2-final-menu7-model.img
echo "== verificacoes =="
python3 tmp-bootstr.py downloads/girotron-15b-llama2-final-menu7-model.img
python3 tmp-modsha.py downloads/girotron-15b-eolita-noscan.img \
    downloads/girotron-15b-llama2-final-menu7-model.img
python3 tmp-mbrdump.py downloads/girotron-15b-llama2-final-menu7-model.img | tail -2
sha256sum downloads/girotron-15b-llama2-final-menu7-model.img