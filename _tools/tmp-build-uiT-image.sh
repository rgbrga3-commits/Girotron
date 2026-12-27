#!/bin/sh
# Build da imagem uiT (2026-12-02): input que morria com o EHCI + rede.
#
# 1) usbd: o companheiro OHCI so e tomado com girotron_usb_legacy=1 (a emulacao
#    PS/2 do BIOS e que alimenta o kbdmux/mousemux do desktop);
# 2) desktop: erro de leitura/select da entrada ja NAO fecha o desktop;
# 3) netinit: casa o driver pelo ID PCI (nao pela posicao dos campos) e guarda
#    o inventario para a sonda; o `ping` diz o resultado da ultima tentativa.
#
# Traz da uiR o pkgin embutido, o cursor por cima e a regra R7 (inet manual).
# Preserva a BOOT.CFG da uiT original; recalcula a geometria ISO/HDC/log.
set -eu
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
OUT=${1:-_tools/downloads/girotron-15b-uiU-eolite-rescan-20261202.img}
REFERENCE=${2:-_tools/downloads/girotron-15b-uiT-key1-20261202.img}
if [ ! -f "$REFERENCE" ]; then
	echo "reference image not found: $REFERENCE" >&2
	exit 1
fi
if [ -e "$OUT" ]; then
	echo "Refusing to overwrite existing output: $OUT" >&2
	exit 1
fi
GIROTRON_PRESERVE_BOOT_CONFIG=1 GIROTRON_IMGRD_COMPRESSED=1 \
	./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh "$OUT" "$REFERENCE"
echo EXIT=$?
ls -l "$OUT"
sha256sum "$OUT"