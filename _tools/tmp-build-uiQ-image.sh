#!/bin/sh
# Build da imagem uiQ (2026-12-02) : FAT32 sem corrupcao, sonda com campos de 64
# bytes, pkgin embutido (HTTP+gzip+tar), cursor sempre por cima, rede no
# arranque e /etc/hosts.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
OUT=_tools/downloads/girotron-15b-uiQ-key1-20261202.img
rm -f "$OUT"
GIROTRON_IMGRD_COMPRESSED=1 ./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	"$OUT" _tools/test-results/girotron-15b-restauracao-base-20261118.img
echo EXIT=$?
ls -l "$OUT"
sha256sum "$OUT"