#!/bin/sh
# tmp-check-ptycmd3.sh - prova final: binario + imagem + rc.local
B=/root/obj.i386/destdir.i386/usr/bin/girotron
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
echo "===BINARIO==="; ls -l $B; sha256sum $B
for s in "Shell CMD" "SHELL (PTY" "nao conheco o comando" "reboot forcado" "PTY: shell reiniciada" "/dev/ptyp" "SHELL FULLSCREEN" "Shell colorida" "SHELL COLORIDA"; do printf "%s=" "$s"; strings $B | grep -c "$s" || true; done
echo "===IMAGEM==="; ls -l $T/downloads/girotron-15b-llama2-final-menu7-model.img; sha256sum $T/downloads/girotron-15b-llama2-final-menu7-model.img
echo "===BOOTCFG==="; timeout 120 python3 $T/tmp-bootcfg.py $T/downloads/girotron-15b-llama2-final-menu7-model.img 2>&1 | head -12
echo "===BOOTSTR==="; timeout 120 python3 $T/tmp-bootstr.py $T/downloads/girotron-15b-llama2-final-menu7-model.img 2>&1 | head -5
