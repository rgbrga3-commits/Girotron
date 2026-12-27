#!/bin/sh
B=/root/obj.i386/destdir.i386/usr/bin/girotron
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
ls -l $B; sha256sum $B
for s in "draw_taskbar" "flush_framebuffer_region" "partial_window" "Shell CMD" "F12 panico" "nao conheco o comando"; do
  printf "%s=" "$s"; strings $B | grep -c "$s" || true
done
echo "===IMAGEM==="; ls -l $T/downloads/girotron-15b-llama2-final-menu7-model.img
sha256sum $T/downloads/girotron-15b-llama2-final-menu7-model.img
