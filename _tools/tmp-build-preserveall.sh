#!/bin/sh
# Controlo: preserva tudo da referencia (kernel, VM, monitor e RAM-root).
# Se esta imagem arrancar, o culpado do ecra preto esta na substituicao da
# RAM-root; se continuar preta, o problema esta na propria cirurgia ISO do
# builder.
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
export GIROTRON_SMP=0
export GIROTRON_PRESERVE_UIW_MODULES=1
OUT=$P/_tools/downloads/girotron-15b-preserveall.img
REF=$P/_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK.img
rm -f "$OUT" "$OUT.modules.json"
echo "output=$OUT"
exec sh "$P/_tools/Build-GiroTron-15b-UsbDrivers-Image.sh" "$OUT" "$REF"
