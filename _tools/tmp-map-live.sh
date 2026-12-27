#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== shell: draw/key/run/poll (linhas) ==="
grep -n "static void draw_shell\|static void shell_key\|static void shell_run\|static void shell_poll\|util_poll()\|shell_poll()" "$F" | head -30
echo
echo "=== caixa externa? (fill_round_rect no draw_shell) ==="
sed -n '/static void draw_shell/,/^}/p' "$F" | head -90
echo
echo "=== shell_poll corpo ==="
sed -n '/^static void shell_poll(void)/,/^}/p' "$F" | head -50
echo
echo "=== util_poll corpo (status/procs) ==="
sed -n '/^static void util_poll(void)/,/^}/p' "$F" | head -70
echo
echo "=== loop principal: onde sao chamados polls ==="
grep -n "util_poll();\|shell_poll();\|llm_poll();\|console_poll()" "$F" | head -20
echo
echo "=== procfs SMP: cpu linhas no guest ==="
grep -rn "cpu[0-9]" /root/minix-src/minix/fs/procfs/*.c 2>/dev/null | head -20
grep -rn "meminfo\|stat" /root/minix-src/minix/fs/procfs/*.c 2>/dev/null | head -30
echo "=== FIM MAP LIVE ==="
