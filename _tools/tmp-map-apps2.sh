#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== Eolita: activate/open file (linhas com enter/open) ==="
grep -n "eolite_activate\|activate_selected\|open_file\|run_associated\|launch_file\|double\|confirm" "$F" | head -60
echo
echo "=== console: correr comando (fork/exec) ==="
grep -n "console_run\|run_console\|/bin/sh.*-c\|execl.*sh" "$F" | head -40
echo
echo "=== cores existentes (rgb) amostra ==="
grep -n "rgb(" "$F" | head -30
echo
echo "=== draw_text / fill_round_rect / botoes ==="
grep -n "static void draw_text\|static void fill_round_rect\|static void draw_button\|_button(" "$F" | head -40
echo
echo "=== player/playback: como lanca ==="
grep -n "girotron_player\|player_ensure\|player_command" "$F" | head -40
echo "=== FIM2 ==="
