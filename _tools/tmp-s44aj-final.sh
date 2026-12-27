#!/bin/sh
# S44AJ: arranque da IMAGEM ENTREGAVEL reconstruida (S44AG) no QEMU com o
# perfil do HP EliteDesk 705 G1 (q35, Opteron_G5, ati-vga, e1000, ohci).
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
pkill -f GiroTronHP44 2>/dev/null || true
sleep 2
cd "$T"
sh tmp-qemu-s44.sh "$T/downloads/girotron-15b-llama2-final-menu7-model.img"
sleep 170
strings /tmp/s44.ser > "$T/tmp-s44final.txt"
wc -c /tmp/s44.ser
tail -14 "$T/tmp-s44final.txt"
