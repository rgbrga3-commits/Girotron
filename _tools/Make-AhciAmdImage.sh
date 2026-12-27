#!/bin/sh
# Imagem com o driver `ahci` com diagnostico para o FCH AMD e a ACL `pci class`
# do servico `ahci` alargada (ver USB-ERROS-E-RESOLUCOES.md §37).
#
# Entra com o driver compilado por Build-GiroTron-AhciDriver.sh (destdir) e substitui:
#   /service/ahci    -> binario novo (inventario PCI no registo de arranque,
#                       sem `panic` quando nao ha controlador)
#   /etc/system.conf -> bloco `pci class` do ahci com 1/6/1, 1/6, 1/1 e 1/4
#
# Uso:
#   sh _tools/Make-AhciAmdImage.sh [imagem-de-entrada] [imagem-de-saida]
set -eu

T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IN=${1:-$T/downloads/girotron-15b-eolita-probe.img}
OUT=${2:-$T/downloads/girotron-15b-ahci-amd.img}
BIN=/root/obj.i386/destdir.i386/service/ahci

cd "$T" || exit 1

if [ ! -f "$BIN" ]; then
    echo "falta $BIN (correr _tools/Build-GiroTron-AhciDriver.sh)" >&2
    exit 1
fi

python3 Patch-GiroTron-MemoryModule.py --extract "$IN" /tmp/ahci-root.mfs \
    >/dev/null
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/ahci-root.mfs \
    service/ahci "$BIN" /tmp/ahci-root2.mfs
python3 Patch-GiroTron-RamRootFile.py --dump /tmp/ahci-root2.mfs \
    etc/system.conf /tmp/ahci-system.conf
python3 Patch-GiroTron-AhciAcl.py /tmp/ahci-system.conf \
    /tmp/ahci-system2.conf
python3 Patch-GiroTron-RamRootFile.py --replace /tmp/ahci-root2.mfs \
    etc/system.conf /tmp/ahci-system2.conf /tmp/ahci-root3.mfs

python3 Patch-GiroTron-MemoryModule.py --replace "$IN" /tmp/ahci-root3.mfs \
    "$OUT"

echo "imagem: $OUT"
sha256sum "$OUT"
python3 List-GiroTron-RamRoot.py /tmp/ahci-root3.mfs service/ahci \
    etc/system.conf