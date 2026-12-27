#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
echo "=== constantes do console ==="
grep -n "CONSOLE_INPUT_MAX\|CONSOLE_CAPACITY\|CONSOLE_VISIBLE_LINES\|CONSOLE_LINE_HEIGHT\|CONSOLE_ROWS_OFFSET\|CONSOLE_INPUT_OFFSET\|CONSOLE_ARGS_OFFSET\|CONSOLE_BUTTON_OFFSET\|CONSOLE_BUTTON_HEIGHT\|CONSOLE_TITLE_OFFSET\|WINDOW_PAD_X\|TITLE_HEIGHT" "$F" | head -40
echo
echo "=== console_read_output / console_text_append ==="
sed -n '7286,7345p' "$F"
echo
echo "=== open_window APP_TERMINAL ==="
sed -n '5200,5215p' "$F"
echo
echo "=== terminal_scroll / terminal_key (cabecalhos) ==="
grep -n "terminal_scroll\|terminal_key" "$F" | head -20
echo "=== FIM SHELL MAP4 ==="
