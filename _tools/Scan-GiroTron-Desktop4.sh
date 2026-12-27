#!/bin/sh
# Levantamento (4a parte): lancamento de processos filhos, ciclo principal,
# helpers de desenho e botoes existentes.
set -u
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c

echo "=== fork/execl ==="
grep -n "fork()" "$D" | head -15
grep -n "execl\|execv" "$D" | head -12
echo "=== contexto do ciclo perto de 7002 ==="
sed -n '6990,7012p' "$D"
echo "=== helper de botoes ==="
grep -n "static void draw_window_button\|window_button\|draw_button\|button_box" "$D" | head -12
echo "=== cores rgb usadas ==="
grep -n "rgb(219, 39, 119)\|rgb(236, 72, 153)\|rgb(15, 118, 110)" "$D" | head -5
echo "=== TITLE_HEIGHT e textos ==="
grep -n "define TITLE_HEIGHT\|static void draw_text(\|static void fill_rect(" "$D" | head -6
echo "=== som: onde o desktop arranca o driver (padrao de filho) ==="
grep -n "som_start\|som_probe\|som_poll\|som_apply" "$D" | head -12