#!/bin/sh
# S58 (2026-12-26): recompila, na arvore DA IMAGEM, o servidor PCI e os tres
# drivers de rede tocados nesta ronda.
#
# Arvore: /root/minix-nonpae-fix-ps2   objdir: /root/obj.i386-nonpae
#   (regra dura: drivers/servicos vem DAQUI; /root/minix-src + /root/obj.i386
#    so' para comandos como o desktop -- ver tmp-s57/nbmake-i386-src).
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
NB=/root/obj.i386-nonpae/nbmake-i386
OBJ=/root/obj.i386-nonpae
TREE=/root/minix-nonpae-fix-ps2/minix

echo "== 1) patches (idempotentes) =="
python3 "$T/tmp-s58-pci-patch.py"
python3 "$T/tmp-s58-rtl8169-patch.py"
python3 "$T/tmp-s58-netdrv-patch.py"

echo "== 2) constroi =="
for d in drivers/bus/pci drivers/net/rtl8169 drivers/net/e1000 \
         drivers/net/virtio_net; do
    cd "$TREE/$d"
    log="/tmp/s58-build-$(basename "$d").log"
    $NB >"$log" 2>&1 || { tail -40 "$log"; exit 1; }
    echo "ok $d"
done

echo "== 3) binarios =="
ls -l "$OBJ/minix/drivers/bus/pci/pci" \
      "$OBJ/minix/drivers/net/rtl8169/rtl8169" \
      "$OBJ/minix/drivers/net/e1000/e1000" \
      "$OBJ/minix/drivers/net/virtio_net/virtio_net"
sha256sum "$OBJ/minix/drivers/bus/pci/pci" \
          "$OBJ/minix/drivers/net/rtl8169/rtl8169" \
          "$OBJ/minix/drivers/net/e1000/e1000" \
          "$OBJ/minix/drivers/net/virtio_net/virtio_net"
echo "== fim =="
