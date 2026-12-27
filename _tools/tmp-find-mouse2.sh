#!/bin/sh
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c
echo "=== definicoes com mouse/pointer/cursor ==="
grep -n "mouse\|pointer\|cursor" "$F" | grep -i "static.*(" | head -60
echo
echo "=== eventos INPUT_ de rato (amostra) ==="
grep -n "INPUT_.*MOUSE\|MOUSE_" "$F" | head -80
