#!/bin/sh
U=/root/minix-src/minix/drivers/usb/usbd/base/usbd.c
C=/root/minix-src/minix/lib/libddekit/src/usb_client.c
S=/root/minix-src/minix/lib/libddekit/src/usb_server.c
D=/root/minix-src/minix/lib/libddekit/src/dde.c
X=/root/minix-src/minix/drivers/usb/usbd/hcd/xhci/xhci.c
H=/root/minix-src/minix/drivers/usb/usb_hid/usb_hid.c

echo "== usbd.c =="
echo -n "  printf na forma antiga: "; grep -c 'printf("%s%s' "$U" || true
echo -n "  macro do tty (deve ser 0): "; grep -c 'USBD_DIAG_TTY' "$U" || true
echo -n "  open no tty (deve ser 0): "; grep -c 'open("/dev/tty00' "$U" || true
echo -n "  uso do tty (0):         "; grep -c '>/dev/tty00' "$U" || true
echo -n "  (mencoes em comentario): "; grep -c 'dev/tty00' "$U" || true
echo -n "  ficheiro do painel:     "; grep -c 'USBD_DIAG_PATH' "$U" || true

echo "== usb_client.c =="
echo -n "  URBCLIENT (deve ser 0): "; grep -c 'URBCLIENT' "$C" || true
echo -n "  client_stats_write:     "; grep -c 'client_stats_write' "$C" || true

echo "== usb_server.c =="
echo -n "  tty_dead (deve ser 0):  "; grep -c 'static int tty_dead' "$S" || true
echo -n "  open no tty (deve ser 0):"; grep -c 'open("/dev/tty00' "$S" || true
echo -n "  (mencoes em comentario): "; grep -c '/dev/tty00' "$S" || true
echo -n "  ficheiro do dispatch:   "; grep -c 'girotron-usb-dispatch.log' "$S" || true
echo -n "  urb_stats_write no init:"; grep -c 'urb_stats_write();' "$S" || true

echo "== usb_hid.c =="
echo -n "  open no tty (deve ser 0): "; grep -c 'open("/dev/tty00' "$H" || true
echo -n "  (mencoes em comentario): "; grep -c '/dev/tty00' "$H" || true
echo -n "  ficheiro proprio:       "; grep -c 'girotron-usb-hid.log' "$H" || true

echo "== dde.c =="
echo -n "  contadores dispatcher:  "; grep -c 'dispatcher_msgs' "$D" || true

echo "== espera com sono nos tres controladores (mm33) =="
printf '  ehci spins:            %s\n' "$(grep -c 'spins <= 32u' /root/minix-src/minix/drivers/usb/usbd/hcd/ehci/ehci.c || true)"
printf '  ohci spins:            %s\n' "$(grep -c 'spins <= 32u' /root/minix-src/minix/drivers/usb/usbd/hcd/ohci/ohci.c || true)"
printf '  xhci spins:            %s\n' "$(grep -c 'spins <= 32u' /root/minix-src/minix/drivers/usb/usbd/hcd/xhci/xhci.c || true)"
printf '  xhci ep_busy/ep_done (0, revertido): %s\n' "$(grep -c 'ep_busy\[\|ep_done\[' "$X" || true)"

echo "== binario =="
B=/root/obj.i386/destdir.i386/service/usbd
ls -la "$B"
echo -n "  strings 'inventory':    "; grep -c 'inventory: before ddekit_pci_init' "$B" || true
echo -n "  strings 'per-endpoint': "; grep -c 'per-endpoint DMA buffers' "$B" || true
echo -n "  tty00 no binario (0):   "; grep -c '/dev/tty00' "$B" || true