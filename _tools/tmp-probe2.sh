#!/bin/bash
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
O=$P/_tools/tmp-probe2.txt
{
  echo "== sendkey / key-sim =="
  grep -rIln "sendkey" "$P/_tools" "$P/minix/releasetools" 2>/dev/null | head -20
  echo "== key-sim =="
  grep -rIln "key-sim\|key_sim\|simular tecla\|simulador" "$P/_tools" "$P/minix/releasetools" "$P/minix/commands" 2>/dev/null | head -20
  echo "== helper =="
  grep -rIln "helper_key\|helper-key\|sim_key\|sim-key" "$P" 2>/dev/null | head -20
  echo "== usb_hid / ps2 emul =="
  grep -rIln "usb_hid\|usbhid" "$P/minix/commands" "$P/minix/releasetools" 2>/dev/null | head -20
  echo "== ohci/ehci in _tools =="
  grep -rIln -i "ohci\|ehci" "$P/_tools" --include=*.sh --include=*.py 2>/dev/null | head -30
  echo "== ohci/ehci in docs =="
  grep -rIln -i "ohci" "$P" --include=*.md 2>/dev/null | head -20
} > "$O" 2>&1
echo "feito: $(wc -l < "$O") linhas"
