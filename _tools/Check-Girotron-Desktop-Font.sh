#!/bin/sh
# Comprova, sem o build completo do MINIX, que a tabela de fonte do desktop e
# draw_text_raw() compilam e aceitam minusculas e os simbolos do console.
set -eu
PROJECT_DIR=$(CDPATH= cd -- "$(dirname -- "$0")/.." && pwd)
SRC="$PROJECT_DIR/minix/commands/girotron/girotron_desktop.c"
WORK=${1:-/tmp/girotron-font-check}
[ -r "$SRC" ] || { echo "missing $SRC" >&2; exit 1; }
rm -rf "$WORK"; mkdir -p "$WORK"
awk '/^static const uint8_t font\[128\]\[5\]/ { in_font = 1 }
     in_font { print }
     in_font && /^\};/ { exit }' "$SRC" > "$WORK/font.c"
awk '/^static void draw_text_raw\(/ { in_fun = 1 }
     in_fun && /^\/\* Botao com cantos/ { exit }
     in_fun { print }' "$SRC" > "$WORK/fun.c"
[ -s "$WORK/font.c" ] && [ -s "$WORK/fun.c" ] || { echo bad_extract >&2; exit 1; }
{
	echo '#include <stdint.h>'
	echo 'static unsigned long calls;'
	echo 'static void fill_rect(int a, int b, int c, int d, uint32_t e)'
	echo '{ (void)a; (void)b; (void)c; (void)d; (void)e; calls++; }'
	cat "$WORK/font.c" "$WORK/fun.c"
	echo 'int main(void)'
	echo '{'
	echo '	unsigned i;'
	echo '	for (i = 0; i < 128; i++) (void)font[i][0];'
	echo '	draw_text_raw(0, 0, "abc xyz ABC 0-9 .:/!?()<>[]{},;=+*@#", 0u, 1);'
	echo '	return calls == 0;'
	echo '}'
} > "$WORK/check.c"
gcc -Wall -Wextra -std=gnu99 -o "$WORK/check" "$WORK/check.c"
"$WORK/check"
echo FONT_OK
