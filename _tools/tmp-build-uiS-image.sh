#!/bin/sh
# Build da imagem uiS (2026-12-02): correcao do input que morria com o EHCI.
#
# 1) usbd: o companheiro OHCI so e tomado com girotron_usb_legacy=1 -- e ele
#    que carrega a emulacao PS/2 do teclado/rato que o desktop le;
# 2) desktop: um erro de leitura no kbdmux (ou no select) ja NAO termina o
#    desktop -- a interface continua e a entrada e reaberta a cada 5 s.
#
# Traz tambem, da uiR: pkgin embutido (HTTP+gzip+tar), cursor por cima e o
# `ping` a reportar o arranque automatico do inet desativado. NAO mexe no boot
# (rc, boot monitor e lista de modulos sao os da uiO) e o Eolita fica intacto.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
OUT=_tools/downloads/girotron-15b-uiS-key1-20261202.img
rm -f "$OUT"
GIROTRON_IMGRD_COMPRESSED=1 ./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
	"$OUT" _tools/test-results/girotron-15b-restauracao-base-20261118.img
echo EXIT=$?
ls -l "$OUT"
sha256sum "$OUT"