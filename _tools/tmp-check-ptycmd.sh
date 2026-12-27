#!/bin/sh
# tmp-check-ptycmd.sh - SO LEITURA: verificar shell_key PTY-CMD
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "===CONTAGENS==="; for p in INPUT_KEY_F12 shell_pty_intercept shell_pty_active "__PTY_REST__" "Shell colorida" "SHELL COLORIDA"; do printf "%s=" "$p"; grep -c "$p" $F; done
echo "===shell_key inicio==="; n=$(grep -n "static void shell_key" $F | tail -1 | cut -d: -f1); echo "shell_key@$n"; sed -n "${n},$((n+30))p" $F
echo "===bloco PTY (primeiras 12 linhas apos shell_pty_active)==="; n=$(grep -n "if (window->shell_pty_active) {" $F | head -1 | cut -d: -f1); echo "ptyblock@$n"; sed -n "${n},$((n+12))p" $F
echo "===intercept==="; grep -n "shell_pty_intercept" $F
