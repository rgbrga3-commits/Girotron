#!/bin/sh
# Teste de isolamento: preserva kernel, VM E monitor de boot da referencia;
# substitui apenas a RAM-root (desktop/llm/modelo). Se arrancar, o culpado do
# ecra preto e o monitor de boot novo; se continuar preto, e a RAM-root.
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
export GIROTRON_SMP=0
export GIROTRON_PRESERVE_UIW_MODULES=0
export GIROTRON_PRESERVE_KERNEL=1
export GIROTRON_PRESERVE_VM=1
export GIROTRON_PRESERVE_BOOT_MONITOR=1
OUT=$P/_tools/downloads/girotron-15b-ramonly.img
REF=$P/_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img
rm -f "$OUT" "$OUT.modules.json"
echo "output=$OUT"
exec sh "$P/_tools/Build-GiroTron-15b-UsbDrivers-Image.sh" "$OUT" "$REF"
