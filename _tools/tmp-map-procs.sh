#!/bin/sh
# tmp-map-procs.sh - SO LEITURA: procs/status refresh + desenho + util_poll
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "===LOCALIZACAO==="; grep -n -e "procs_refresh" -e "status_refresh" -e "util_poll" -e "draw_procs" -e "draw_status" -e "util_child" -e "util_status" $F | head -60
echo "===util_poll==="; n=$(grep -n "^static void util_poll" $F | cut -d: -f1); echo "util_poll@$n"; sed -n "${n},$((n+90))p" $F
echo "===draw_procs==="; n=$(grep -n "^static void draw_procs" $F | cut -d: -f1); echo "draw_procs@$n"; sed -n "${n},$((n+80))p" $F
