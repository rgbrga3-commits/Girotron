#!/bin/sh
# S44AH: verificacao da imagem entregavel reconstruida (S44AG/S44AD).
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T"
sh Verify-GiroTron-Final-Image.sh \
    downloads/girotron-15b-llama2-final-menu7-model.img \
    > "$T/tmp-s44verify.txt" 2>&1
tail -25 "$T/tmp-s44verify.txt"
sha256sum downloads/girotron-15b-llama2-final-menu7-model.img
