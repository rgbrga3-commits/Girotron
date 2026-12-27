#!/bin/sh
# Imagem com (1) o Eolita a descobrir as unidades REAIS em /dev e (2) o script
# `block` do devmand com fim de linha UNIX (ver USB-ERROS-E-RESOLUCOES.md §38).
#
# O que muda face a imagem de entrada:
#   /usr/bin/girotron          -> binario novo, com `eolite_scan_sources()` a
#                                 varrer /dev em vez de adivinhar nomes. O
#                                 devmand publica o pendrive com a instancia
#                                 dele (/dev/usb_disk2, /dev/usb_disk6, ...) e
#                                 a lista fixa usb_disk0..3 nunca o encontrava.
#   /etc/devmand/scripts/block -> script do PROJETO com fim de linha LF. A copia
#                                 que estava na RAM-root tinha CRLF e o MINIX
#                                 respondia "sh: /etc/devmand/scripts/block: not
#                                 found": os nos /dev/usb_diskNpM nunca eram
#                                 criados e o pendrive nao tinha volume nenhum
#                                 para o Eolita montar.
#
# Uso:
#   sh _tools/Make-EolitaDevScanImage.sh [imagem-de-entrada] [imagem-de-saida]
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IN=${1:-$T/downloads/girotron-15b-ahci-amd.img}
OUT=${2:-$T/downloads/girotron-15b-eolita-devscan.img}
BIN=/root/obj.i386/destdir.i386/usr/bin/girotron
BLOCK=$P/minix/releasetools/girotron-devmadm-block.sh

cd "$T" || exit 1

if [ ! -f "$BIN" ]; then
    echo "falta $BIN (correr _tools/tmp-build-desktop.sh)" >&2
    exit 1
fi
# Guarda de regressao: o script tem de ter fim de linha UNIX ANTES de entrar.
if grep -q "$(printf '\r')" "$BLOCK"; then
    echo "$BLOCK tem CRLF: o MINIX nao o consegue executar" >&2
    exit 1
fi

python3 Patch-GiroTron-MemoryModule.py --extract "$IN" /tmp/devscan-root.mfs \
    >/dev/null
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/devscan-root.mfs \
    usr/bin/girotron "$BIN" /tmp/devscan-root2.mfs
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/devscan-root2.mfs \
    etc/devmand/scripts/block "$BLOCK" /tmp/devscan-root3.mfs
python3 Patch-GiroTron-MemoryModule.py --replace "$IN" /tmp/devscan-root3.mfs \
    "$OUT"

echo "imagem: $OUT"
sha256sum "$OUT"
python3 List-GiroTron-RamRoot.py /tmp/devscan-root3.mfs usr/bin/girotron
python3 List-GiroTron-RamRoot.py /tmp/devscan-root3.mfs \
    etc/devmand/scripts/block
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/devscan-root3.mfs \
    usr/bin/girotron /tmp/devscan-eolita.bin
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/devscan-root3.mfs \
    etc/devmand/scripts/block /tmp/devscan-block.sh
sha256sum "$BIN" /tmp/devscan-eolita.bin "$BLOCK" /tmp/devscan-block.sh
