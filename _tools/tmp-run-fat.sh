#!/bin/sh
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
python3 "$T/tmp-strip-cr.py" "$T/Make-GiroTron-Llama2ModelFat.sh" >/dev/null 2>&1 || true
exec sh "$T/Make-GiroTron-Llama2ModelFat.sh" \
    "$T/downloads/girotron-15b-llama2-final-menu7.img" \
    "$T/downloads/girotron-15b-llama2-final-menu7-model.img"
