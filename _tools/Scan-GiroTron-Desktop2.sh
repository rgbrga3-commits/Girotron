#!/bin/sh
# Levantamento (2a parte): janela, abertura de apps, botoes clicaveis,
# desenho das apps existentes e parsing de argumentos do desktop/player.
set -u
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c

echo "=== struct app_window ==="
grep -n "struct app_window {" -A 45 "$D" | head -55
echo "=== open_window ==="
grep -n "static .*open_window" "$D" | head -5
echo "=== app_title / app_catalog uso ==="
grep -n "app_catalog\[" "$D" | head -12
echo "=== desenho das apps existentes ==="
grep -n "static void draw_home\|static void draw_memory\|static void draw_storage\|static void draw_terminal\|static void draw_files" "$D" | head -10
echo "=== botoes clicaveis (exemplos) ==="
grep -n "_button_hit\|button_at\|click_" "$D" | head -25
echo "=== main / argumentos ==="
grep -n "int main(" -A 40 "$D" | head -50
echo "=== chamadas de desktop_icons_rescan ==="
grep -n "desktop_icons_rescan()" "$D" | head -8
echo "=== teclas que abrem apps ==="
grep -n "open_window(APP" "$D" | head -20