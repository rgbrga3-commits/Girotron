#!/bin/sh
# Imagem da ronda 2026-12-12 (opcao 4 do §40): o arranque deixa de sondar o
# disco USB e a interface fica utilizavel com um pendrive ligado.
#
# O que muda face a imagem de entrada:
#   /usr/bin/girotron          -> binario com o Eolita a descobrir /dev no
#                                 filho da sonda (o devmand publica o pendrive
#                                 como /dev/usb_disk2, /dev/usb_disk6, ... e a
#                                 lista fixa usb_disk0..3 nunca o encontrava) e
#                                 com o ciclo principal sem I/O de dispositivo
#                                 nem rastos de diagnostico.
#   /etc/devmand/scripts/block -> script do projeto em LF e com 5 nos por
#                                 dispositivo (p0..p3 + disco inteiro) em vez de
#                                 21. Sem LF o MINIX responde "sh: .../block:
#                                 not found" e o pendrive nunca tem volume.
#   /usr/etc/rc.local          -> `girotron_boot_usb_probe=no` por omissao: nem
#                                 o worker do boot-log nem o `start_hdc_startup`
#                                 varrem /dev/usb_disk* no arranque. Nesta
#                                 emulacao OHCI cada operacao ao pendrive leva
#                                 ~50 s e o VFS do MINIX e' servidor unico, pelo
#                                 que o desktop ficava sem escrever no registo
#                                 nem no framebuffer (12-15 frames e congelava).
#
# Uso:
#   sh _tools/Make-EolitaNoScanImage.sh [imagem-de-entrada] [imagem-de-saida]
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
IN=${1:-$T/downloads/girotron-15b-ahci-amd.img}
OUT=${2:-$T/downloads/girotron-15b-eolita-noscan.img}
BIN=/root/obj.i386/destdir.i386/usr/bin/girotron
BLOCK=$P/minix/releasetools/girotron-devmadm-block.sh
RCLOCAL=$P/minix/releasetools/girotron-15b-rc.local
AHCI=/root/obj.i386/destdir.i386/service/ahci

cd "$T" || exit 1

for FILE in "$BIN" "$BLOCK" "$RCLOCAL"; do
    if [ ! -f "$FILE" ]; then
        echo "falta $FILE" >&2
        exit 1
    fi
done
# Guarda de regressao: os scripts entram na imagem como estao. Um CRLF aqui
# deu "sh: /etc/devmand/scripts/block: not found" e "o Eolita nao monta".
for FILE in "$BLOCK" "$RCLOCAL"; do
    if grep -q "$(printf '\r')" "$FILE"; then
        echo "$FILE tem CRLF: o MINIX nao o consegue executar" >&2
        exit 1
    fi
done

python3 Patch-GiroTron-MemoryModule.py --extract "$IN" /tmp/noscan-root.mfs \
    >/dev/null
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/noscan-root.mfs \
    usr/bin/girotron "$BIN" /tmp/noscan-root2.mfs
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/noscan-root2.mfs \
    etc/devmand/scripts/block "$BLOCK" /tmp/noscan-root3.mfs
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/noscan-root3.mfs \
    usr/etc/rc.local "$RCLOCAL" /tmp/noscan-root4.mfs
# Driver ahci instrumentado (opcional): o ensaio da ronda 2026-12-12 mostrou
# SIGSEGV na inicializacao do HBA, com marcas `ahci: init N` para localizar a
# linha. Se o driver nao estiver compilado, a imagem sai igual a entrada.
if [ -f "$AHCI" ]; then
    python3 Patch-GiroTron-RamRootFile.py --replace /tmp/noscan-root4.mfs \
        service/ahci "$AHCI" /tmp/noscan-root5.mfs
    echo "driver ahci: $AHCI"
else
    cp /tmp/noscan-root4.mfs /tmp/noscan-root5.mfs
fi
python3 Patch-GiroTron-MemoryModule.py --replace "$IN" /tmp/noscan-root5.mfs \
    "$OUT"

echo "imagem: $OUT"
sha256sum "$OUT"
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/noscan-root5.mfs \
    usr/bin/girotron /tmp/noscan-eolita.bin
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/noscan-root5.mfs \
    etc/devmand/scripts/block /tmp/noscan-block.sh
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/noscan-root5.mfs \
    usr/etc/rc.local /tmp/noscan-rc.sh
sha256sum "$BIN" /tmp/noscan-eolita.bin "$BLOCK" /tmp/noscan-block.sh \
    "$RCLOCAL" /tmp/noscan-rc.sh
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/noscan-root5.mfs \
    service/ahci /tmp/noscan-ahci.bin
sha256sum "$AHCI" /tmp/noscan-ahci.bin
grep -n "girotron_boot_usb_probe=" /tmp/noscan-rc.sh | head -3
grep -n "^DEVSUFFIXES=" /tmp/noscan-block.sh