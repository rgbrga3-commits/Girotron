#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
F=$P/minix/drivers/usb/usbd/base/i386/usbd_i386.c
echo "=== usbd_i386.c: legacy / ehci+ohci / PS/2 emulation ==="
grep -n "legacy\|ehci+ohci\|PS/2 emulation\|carries the BIOS\|companion\|ohci" "$F" | head -100
echo
echo "=== USB-ERROS-E-RESOLUCOES: linhas de legacy/ehci+ohci/opcao 1 ==="
grep -n "girotron_usb_legacy\|ehci+ohci\|opcao 1\|opção 1\|AUTO" "$P/USB-ERROS-E-RESOLUCOES.md" | head -60
