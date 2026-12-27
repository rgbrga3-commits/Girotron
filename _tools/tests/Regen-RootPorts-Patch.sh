#!/bin/sh
# Regenera minix-3.3.0-usbd-root-ports.patch como diff "pristina -> atual"
# para os ficheiros que ele toca, e valida com patch --reverse --dry-run.
# O aplicador verifica marcadores na arvore (nao o conteudo do patch), por isso
# atualizar o ficheiro nao altera o build; serve para o patch voltar a
# corresponder a arvore atual.
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
SRC=/root/minix-src
BASE=/root/minix-pristine
OUT=$P/minix/patches/minix-3.3.0-usbd-root-ports.patch

if [ -f "$OUT" ]; then
	cp -f "$OUT" "$OUT.orig-20261127"
fi
: > "$OUT"
for rel in \
	minix/drivers/usb/usbd/include/usbd/hcd_interface.h \
	minix/drivers/usb/usbd/hcd/hcd.c \
	minix/drivers/usb/usbd/include/usbd/hcd_common.h \
	minix/drivers/usb/usbd/hcd/hcd_common.c \
	minix/drivers/usb/usbd/hcd/musb/musb_am335x.c ; do
	if [ -f "$BASE/$rel" ] && [ -f "$SRC/$rel" ]; then
		diff -u --label "a/$rel" --label "b/$rel" \
			"$BASE/$rel" "$SRC/$rel" >> "$OUT" || true
	else
		echo "skip (missing in base or src): $rel" >&2
	fi
done
echo "WROTE $OUT ($(wc -l < "$OUT") linhas)"
if (cd "$SRC" && patch -p1 --reverse --dry-run --batch < "$OUT" >/dev/null 2>&1); then
	echo "REVERSE_CHECK_OK"
else
	echo "REVERSE_CHECK_FAILED"
fi