#!/bin/sh
# Sonda 3 (so leitura): trechos exactos do system.conf, /etc/rc (edit), fstab, MAKEDEV, devmand-run
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
ROOT=/tmp/final-root.mfs
get() { python3 tmp-dumpfile.py "$ROOT" "$1" "$2" >/dev/null 2>&1; }

get etc/system.conf /tmp/p3-system.conf
echo "=== NOMES service ==="
grep -n "^service " /tmp/p3-system.conf
echo
echo "=== system.conf: pci / procfs / es1370 / es1371 ==="
sed -n '310,475p' /tmp/p3-system.conf | nl -ba -v310

echo
echo "=== /etc/rc (linhas 1-130) ==="
get etc/rc /tmp/p3-etc-rc
sed -n '1,130p' /tmp/p3-etc-rc | nl -ba

echo
echo "=== /etc/fstab ==="
get etc/fstab /tmp/p3-fstab && cat -A /tmp/p3-fstab

echo
echo "=== /dev/MAKEDEV: audio/mixer ==="
get dev/MAKEDEV /tmp/p3-makedev && grep -n -e audio -e mixer /tmp/p3-makedev | head -30

echo
echo "=== /etc/girotron-devmand-run ==="
get etc/girotron-devmand-run /tmp/p3-devmand-run && cat /tmp/p3-devmand-run

echo
echo "=== system.conf.d/rtl8169 (ja visto) + tipo net ==="
get etc/system.conf.d/rtl8169 /tmp/p3-rtl8169 && grep -n -e '^service' -e 'type' -e 'pci device' /tmp/p3-rtl8169

echo "=== FIM PROBE3 ==="
