#!/bin/sh
# Restaura a imagem final a partir da copia byte-a-byte da f7902b30...,
# com verificacao de sha (a copia anterior falhou: cp interrompido).
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/downloads
SRC=$D/girotron-15b-llama2-final-menu7-model.QUEBRADA-f7902b30.img
DST=$D/girotron-15b-llama2-final-menu7-model.img
echo "origem: $SRC"
sha256sum "$SRC" || exit 1
cp "$SRC" "$DST.tmp" || exit 1
mv "$DST.tmp" "$DST" || exit 1
echo "=== SHA RESTAURADO ==="
sha256sum "$DST" "$SRC"
ls -l "$DST" "$SRC"
