#!/bin/sh
# Levantamento (3a parte): main/argumentos, teclas livres, estilo de desenho.
set -u
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c

echo "=== main ==="
grep -n "^int main" "$D" | head -5
grep -n "vga-ui\|argv\[" "$D" | head -15
echo "=== teclas usadas (F1..F12) ==="
grep -n "INPUT_KEY_F[0-9]*" "$D" | head -30
echo "=== draw_home (estilo) ==="
grep -n "static void draw_home" -A 60 "$D" | head -70
echo "=== draw_button / helpers ==="
grep -n "static void draw_button\|static void fill_rect\|static void draw_text(\|static void draw_text_raw" "$D" | head -10