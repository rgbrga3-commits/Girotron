#!/bin/bash
# Sondas de leitura (temporario): shell_feed, shell_run, shell_poll, draw_shell.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/commands/girotron/girotron_desktop.c
{
  echo "##### 18295-18435 (feed/run/poll)"
  sed -n '18295,18435p' "$F"
  echo "##### draw_shell 18437-18546"
  sed -n '18437,18546p' "$F"
  echo "##### constantes do shell"
  grep -n "SHELL_ROWS_MAX\|SHELL_COLS_MAX\|shell_grid\[SHELL\|console_text\[\|console_text_length\[\|CONSOLE_INPUT_MAX\|shell_hist_lines\|SHELL_HIST" "$F" | head -40
} > "$P/_tools/tmp-e6.txt" 2>&1
echo ok