#!/bin/sh
# Descarrega o modelo TinyStories 15M e o tokenizer do llama2.c (via WSL).
set -eu
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/models
M=https://huggingface.co/karpathy/tinyllamas/resolve/main/stories15M.bin
T=https://github.com/karpathy/llama2.c/raw/master/tokenizer.bin
mkdir -p "$D"
cd "$D"
if command -v wget >/dev/null 2>&1; then
    echo "wget: $(command -v wget)"
    wget -q -O stories15M.bin "$M"
    wget -q -O tokenizer.bin "$T"
else
    echo "wget indisponivel; a usar curl"
    curl -fsSL -o stories15M.bin "$M"
    curl -fsSL -o tokenizer.bin "$T"
fi
echo "== descarregados =="
ls -l stories15M.bin tokenizer.bin
sha256sum stories15M.bin tokenizer.bin
