#!/bin/sh
X=/root/minix-src/minix/drivers/usb/usbd/hcd/xhci/xhci.c
H=/root/minix-src/minix/drivers/usb/usbd/hcd/xhci
R=/root/minix-src/minix/drivers/usb/usbd

echo "== active_slot =="
grep -n 'active_slot' "$X"

echo
echo "== active_port =="
grep -n 'active_port' "$X" | head -30

echo
echo "== transfer_ (campos) =="
grep -n 'transfer_active\|transfer_slot\|transfer_dci\|transfer_device\|transfer_endpoint\|transfer_control\|transfer_in\b' "$X" | head -60

echo
echo "== data_memory / data_physical =="
grep -n 'data_memory\|data_physical' "$X" | head -40

echo
echo "== struct xhci_controller =="
grep -n 'struct xhci_controller' "$H"/*.h | head