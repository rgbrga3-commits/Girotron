#!/bin/sh
set -eu
F=/root/minix-src/minix/servers/input/input.c
echo "== tamanho =="; wc -l "$F"
echo "== grep select/read/deliver/fifo =="
grep -n 'select\|input_read\|input_select\|deliver\|ring\|head\|tail\|mux\|DEV\b' "$F" | head -70
echo INPUT_EXPLORE3_DONE