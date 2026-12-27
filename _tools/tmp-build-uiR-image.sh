#!/bin/sh
# Build da imagem uiR (2026-12-02) : pkgin embutido (HTTP+gzip+tar), cursor
# sempre por cima e o `ping` a dizer que o arranque automatico do inet esta
# DESATIVADO (R7 do PROCEDIMENTO-GERAL).
#
# NAO mexe no arranque: o rc, o boot monitor e a lista de modulos sao os que
# construiram a uiO. O Eolita (girotron_fat.c) fica intacto.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
OUT=_tools/downloads/girotron-15b-uiR-key1-20261202.img
rm -f "$OUT"
GIROTRON_IMGRD_COMPRESSED=1 ./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	"$OUT" _tools/test-results/girotron-15b-restauracao-base-20261118.img
echo EXIT=$?
ls -l "$OUT"
sha256sum "$OUT"