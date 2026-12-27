#!/bin/sh
# Levantamento do desktop GiroTron: apps, dock, som, icones do ambiente de
# trabalho e ligacao ao /dev/audio. Serve para planear alteracoes sem abrir o
# ficheiro inteiro (13 mil linhas).
set -u
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c

echo "=== enum app_id ==="
grep -n "enum app_id" -A 20 "$D" | head -30
echo "=== APP_ constante / nomes ==="
grep -n "APP_COUNT\|APP_FILES\|APP_TERM\|APP_SOM\|APP_DISK" "$D" | head -25
echo "=== dock ==="
grep -n "dock" "$D" | head -40
echo "=== som / volume ==="
grep -n "som_\|volume" "$D" | head -40
echo "=== handle_key (abrir apps) ==="
grep -n "handle_key" "$D" | head -12
echo "=== icones do ambiente de trabalho ==="
grep -n "desktop_icon\|desktop_draw\|DESKTOP_DIR" "$D" | head -25
echo "=== audio (/dev) ==="
grep -n "/dev/audio\|DSPIO\|MIXIO\|audio" "$D" | head -25
echo "=== listagem de ficheiros (Eolita) ==="
grep -n "eolite_list\|eolite_play\|play_sound\|ao\|wav" "$D" | head -25