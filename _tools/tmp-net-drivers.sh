#!/bin/sh
# Como o driver rtl8169 reage quando nao ha placa (2026-12-21, S43).
D=/root/minix-src/minix/drivers/net
for f in rtl8169/rtl8169.c e1000/e1000.c rtl8139/rtl8139.c virtio_net/virtio_net.c; do
    echo "===== $f"
    grep -n -E 'pci_find_dev|exit\(|panic|return 0;|int main|driver_main|no .*found|not found' \
        "$D/$f" | head -20
done