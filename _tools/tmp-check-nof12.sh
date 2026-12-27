#!/bin/sh
# tmp-check-nof12.sh - prova: F12 removido, Shell CMD mantida
B=/root/obj.i386/destdir.i386/usr/bin/girotron
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
ls -l $B; sha256sum $B
for s in "F12 panico" "Shell CMD" "SHELL (PTY" "nao conheco o comando" "/dev/ptyp" "reboot forcado"; do
  printf "%s=" "$s"; strings $B | grep -c "$s" || true
done
echo "===IMAGEM==="; ls -l $T/downloads/girotron-15b-llama2-final-menu7-model.img
sha256sum $T/downloads/girotron-15b-llama2-final-menu7-model.img
