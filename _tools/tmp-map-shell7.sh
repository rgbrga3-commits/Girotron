#!/bin/sh
# tmp-map-shell7.sh - SO LEITURA: ordem ESC/F12, aliases console, rgb()
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "===RGB==="; grep -n "#define rgb(\|static.*rgb(" $F | head
echo "===F12==="; grep -n "INPUT_KEY_F12\|INPUT_KEY_ESCAPE" $F | head -30
echo "===ORDEM handle_key (15130-15200)==="; sed -n "15130,15200p" $F
echo "===console_run aliases==="; grep -n -e "\"rede\"" -e "\"inet\"" -e "\"sonda\"" -e "girotron-netinit" -e "CONSOLE_CLIPBOARD" $F | head -40
echo "===util_close_window==="; grep -n "util_close_window" $F | head
echo "===close_window def==="; grep -n -e "static void close_window" -e "static void util_close_window" $F
