#!/bin/sh
# tmp-map-shell6.sh - mapear shell/pty actual no desktop (SO LEITURA)
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "===FUNCOES SHELL/PTY/CONSOLE==="; grep -n -e "shell_" -e "pty_" -e "console_" -e "APP_SHELL" -e "draw_shell" -e "shell_key" -e "shell_poll" -e "shell_feed" -e "shell_exec" -e "shell_hist" -e "shell_alt" $F | head -200
echo "===INCLUDES==="; sed -n "1,60p" $F
echo "===ENUM app_kind + catalogo==="; grep -n "APP_SHELL\|app_kind\|APP_TERM\|APP_HOME" $F | head -60
echo "===shell lines count==="; grep -n "SHELL" $F | head -120
