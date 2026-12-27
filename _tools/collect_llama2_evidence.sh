#!/bin/sh
# Reune as provas do teste QEMU (WSL) do porte do llama2 e converte o
# screendump para PNG.
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
T=$P/_tools
R=$T/test-results
mkdir -p "$R"
cp -f /tmp/llama2-screen.ppm "$R/llama2-screen.ppm"
cp -f /tmp/llama2-serial.log "$R/llama2-serial.log"
python3 "$T/ppm2png.py" "$R/llama2-screen.ppm" "$R/llama2-screen.png"
echo "== linhas no serial =="
wc -l "$R/llama2-serial.log"
echo "== marcadores =="
grep -n -i -e desktop -e eolita -e girotron_ -e relogio -e clock \
    -e framebuffer -e vbe "$R/llama2-serial.log" | tail -n 30 || true
echo "== fim do serial =="
tail -n 15 "$R/llama2-serial.log" || true
echo "== ficheiros =="
ls -l "$R"/llama2-screen.png "$R"/llama2-screen.ppm "$R"/llama2-serial.log
