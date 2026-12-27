#!/bin/sh
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "=== handle_mouse / eventos de rato ==="
grep -n "handle_mouse\|INPUT_MOUSE\|mouse_dx\|mouse_dy\|rel_x\|rel_y\|pointer" "$F" | head -80
echo
echo "=== referencias a escala/speed ==="
grep -n "SPEED\|scale\|SCALE\|velocidade" "$F" | head -40
