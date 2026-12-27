#!/bin/sh
# tmp-check-ptycmd2.sh - prova do binario na imagem (strings + rc.local)
set -x
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
B=/root/obj.i386/destdir.i386/usr/bin/girotron
ls -l $B; sha256sum $B
echo "===STRINGS PTY-CMD==="; for s in "Shell CMD" "SHELL (PTY" "nao conheco o comando" "reboot forcado" "PTY: shell reiniciada" "/dev/ptyp" "SHELL FULLSCREEN"; do printf "%s=" "$s"; strings $B | grep -c "$s"; done
echo "===NAO DEVE TER==="; for s in "Shell colorida" "SHELL COLORIDA" "interact.io"; do printf "%s=" "$s"; strings $B | grep -c "$s" || true; done
echo "===TITULO DOCK==="; strings $B | grep -x "Shell" | head -3
echo "===IMAGEM==="; ls -l $T/downloads/girotron-15b-llama2-final-menu7-model.img; sha256sum $T/downloads/girotron-15b-llama2-final-menu7-model.img
echo "===RC.LOCAL==="; timeout 120 python3 $T/tmp-bootcfg.py $T/downloads/girotron-15b-llama2-final-menu7-model.img 2>&1 | head -30
