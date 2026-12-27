#!/bin/sh
# Diagnostico: o binario usbd instalado tem os rastos que a sonda mostrou?
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix

echo "=== rc: onde escreve girotron-hdc.log ==="
grep -n "girotron-hdc.log" "$P/minix/releasetools/girotron_x86.rc" | head -20

echo
echo "=== fonte usbd_i386.c (WSL) ==="
grep -n "inventory: before ddekit_pci_init" \
	/root/minix-src/minix/drivers/usb/usbd/base/i386/usbd_i386.c || echo "AUSENTE no fonte"

echo
echo "=== candidatos usbd (ELF) ==="
find /root/obj.i386/destdir.i386 -name 'usbd' -type f | while read -r f; do
	if file "$f" | grep -q ELF; then
		printf '%s\n' "$f"
		ls -la "$f"
		echo -n "  inventory trace: "
		grep -c 'inventory: before ddekit_pci_init' "$f" || true
		echo -n "  before HCD init: "
		grep -c 'before HCD initialization' "$f" || true
		echo -n "  after HCD init : "
		grep -c 'after HCD initialization' "$f" || true
		echo -n "  Built string   : "
		strings "$f" | grep -m1 'USBD: Built' || echo "(sem string de build)"
	fi
done