#!/bin/sh
# Verificacao da reversao para a base uiO.
#
# Constroi uma imagem a partir da arvore revertida para /tmp (nao cria artefacto
# em _tools/downloads) e compara o binario `girotron` com o da uiO:
#   a8546b8d66e88ebab36fb72db66d9bbc36857374b8b901a62a7da215a650bd86
# Se os dois coincidirem, o codigo da arvore E o codigo da uiO.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
OUT=/tmp/verify-uiO-base.img
rm -f "$OUT"
GIROTRON_IMGRD_COMPRESSED=1 ./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	"$OUT" _tools/test-results/girotron-15b-restauracao-base-20261118.img
echo "--- binario girotron construido ---"
sha256sum /root/obj.i386/destdir.i386/usr/bin/girotron
ls -l /root/obj.i386/destdir.i386/usr/bin/girotron
echo "--- esperado (uiO) ---"
echo "a8546b8d66e88ebab36fb72db66d9bbc36857374b8b901a62a7da215a650bd86  usr/bin/girotron (429132 bytes)"
rm -f "$OUT"