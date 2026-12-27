#!/bin/sh
# tmp-map-f12.sh - SO LEITURA: mencoes F12/panico na shell + pausa do ciclo principal
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "===F12/panico==="; grep -n -e "INPUT_KEY_F12" -e "panico" -e "pânico" $F
echo "===select/usleep no ciclo==="; grep -n -e "usleep" -e "select(" -e "nanosleep" -e "DESKTOP_HEARTBEAT" $F | head -40
