#!/bin/sh
# Reconstroi o servico usbd (HCD OHCI/EHCI/UHCI/xHCI + servidor de URBs) a
# partir da fonte do projeto.
#
# 2026-12-17: o rasto "setup device/endpoint" era escrito a CADA transferencia
# (`ohci_setup_device`/`ehci_setup_device` sao chamados por hcd.c em
# hcd_setup_packet e hcd_data_transfer). Nos endpoints de interrupcao do
# teclado e do rato (intervalo de 10 ms) isso enchia e truncava
# /var/run/girotron-hdc.log sem parar e o usbd passava o tempo a escrever o
# registo -- era o trabalho continuo que atrasava a interface. Este script
# reconstroi o servico com a correcao (rasto so' na primeira preparacao de cada
# par endereco/endpoint) e com uma so' write() por linha de diagnostico.
#
# Saida: /root/obj.i386/destdir.i386/service/usbd
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
S=/root/minix-src
O=/root/obj.i386
T="$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)"
D="$O/destdir.i386"

echo "== normalizar CR dos fontes do usbd =="
python3 "$P/_tools/tmp-strip-cr.py" "$P/minix/drivers/usb/usbd/hcd/ohci/ohci.c" \
    >/dev/null 2>&1 || true
python3 "$P/_tools/tmp-strip-cr.py" "$P/minix/drivers/usb/usbd/hcd/ehci/ehci.c" \
    >/dev/null 2>&1 || true
python3 "$P/_tools/tmp-strip-cr.py" "$P/minix/drivers/usb/usbd/base/usbd.c" \
    >/dev/null 2>&1 || true

echo "== copiar fonte para a arvore de construcao =="
cp "$P/minix/drivers/usb/usbd/hcd/ohci/ohci.c" "$S/minix/drivers/usb/usbd/hcd/ohci/ohci.c"
cp "$P/minix/drivers/usb/usbd/hcd/ehci/ehci.c" "$S/minix/drivers/usb/usbd/hcd/ehci/ehci.c"
cp "$P/minix/drivers/usb/usbd/base/usbd.c"    "$S/minix/drivers/usb/usbd/base/usbd.c"

cd "$S/minix/drivers/usb/usbd/base/i386"
# O -B do nbmake nao forca recompilacao (nao e' o -B do GNU make): sem apagar
# os objectos o binario sai igual e a correcao nao entra na imagem.
rm -f ohci.o ehci.o usbd.o usbd
ARCH=i386 OBJ="$O" CROSS_TOOLS="$T/bin" DESTDIR="$D" \
    "$T/bin/nbmake-i386" -B all install 2>&1 | tail -n 25

echo "== resultado =="
ls -l "$D/service/usbd"
sha256sum "$D/service/usbd"