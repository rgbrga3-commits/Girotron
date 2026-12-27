#!/bin/sh
# Constroi a linhagem 15b SMP+nao-PAE preservando o kernel e o VM da referencia
# (a arvore /root/minix-src tem codigo PAE ativo, pelo que o kernel/VM alias
# construidos a partir dela nao servem) e substituindo apenas a RAM-root (que
# leva o desktop, o girotron_llm e o modelo) e o monitor de boot (menu 1..7).
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
export GIROTRON_SMP=0
# 320 = valor com que o kernel da referencia foi construido (patch
# minix-3.3.0-girotron-ramroot.patch). Um kernel preservado com uma RAM-root de
# 448 MiB (tamanho a que o kernel nao esta dimensionado) provoca reboot.
export RAMROOT_SIZE=320
# GIROTRON_PAE nao e exportado de proposito: a guarda "clean non-PAE MINIX
# source tree" (apply-girotron-minix-patches.sh) so dispara quando GIROTRON_PAE=0
# e explicito. Como o kernel e o VM PAE construidos a partir da arvore sao
# descartados (preservados da referencia), nao ha mistura de codigo PAE activo.

export GIROTRON_PRESERVE_UIW_MODULES=0
export GIROTRON_PRESERVE_KERNEL=1
export GIROTRON_PRESERVE_VM=1
OUT=$P/_tools/downloads/girotron-15b-smp-nonpae.img
REF=$P/_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img
rm -f "$OUT" "$OUT.modules.json"
echo "output=$OUT"
echo "reference=$REF"
exec sh "$P/_tools/Build-GiroTron-15b-UsbDrivers-Image.sh" "$OUT" "$REF"
