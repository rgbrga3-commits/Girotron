#!/bin/sh
# Entrega final a partir da REFERENCIA (SMP+nao-PAE, drivers bons):
#   camada llama2 -> menu 1..7 -> modelo numa FAT32 dentro do .img.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
REF=$T/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img
[ -f "$REF" ] || { echo "falta a referencia: $REF" >&2; exit 1; }

echo "== camada llama2 sobre a referencia =="
sh "$T/Make-Llama2Image.sh" "$REF" "$T/downloads/girotron-15b-llama2-ref.img"

echo "== menu 1..7 =="
cd "$T"
rm -f downloads/girotron-15b-llama2-ref-menu7.img
python3 tmp-menu7-patch.py downloads/girotron-15b-llama2-ref.img downloads/girotron-15b-llama2-ref-menu7.img

echo "== modelo na FAT dentro da imagem =="
rm -f downloads/girotron-15b-llama2-ref-menu7-model.img
sh "$T/Make-GiroTron-Llama2ModelFat.sh" "$T/downloads/girotron-15b-llama2-ref-menu7.img" "$T/downloads/girotron-15b-llama2-ref-menu7-model.img"

echo "== FIM =="
