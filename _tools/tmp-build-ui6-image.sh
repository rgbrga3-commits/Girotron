#!/bin/sh
# ui6: padding das janelas + submenus do dock automaticos + sonda FAT32
# verificada (flush do FSInfo, fim de ficheiro, releitura do dispositivo).
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
OUT=_tools/downloads/girotron-15b-ui6-20261129.img
rm -f "$OUT"
GIROTRON_IMGRD_COMPRESSED=1 ./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh "$OUT" _tools/test-results/girotron-15b-restauracao-base-20261118.img
echo BUILD_EXIT=$?
ls -l "$OUT"
sha256sum "$OUT"