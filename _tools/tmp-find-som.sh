#!/bin/sh
set -eu
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "=== som_activate chamadas"
grep -n "som_activate(" "$F" | head -20
echo "=== som_report chamadas"
grep -n "som_report(" "$F" | head -20
echo "=== som_icon / clique"
grep -n -e "som_icon_box" -e "som_icon_draw" -e "som_volume_" "$F" | head -20
echo "=== player (tocar)"
grep -n -e "player_play" -e "player_key" -e "start_play" -e "player_spawn" "$F" | head -20