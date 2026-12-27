#!/bin/bash
# Sonda 3 (temporaria): ferramentas de simulacao de teclas e ohci/ehci.
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
O=$P/_tools/tmp-probe3.txt
cd "$P" || exit 1
{
  echo "== sendkey (scripts _tools) =="
  grep -Il "sendkey" _tools/*.py _tools/*.sh 2>/dev/null | head -20
  echo "== key-sim / simular (scripts e docs) =="
  grep -Il -i -e "key-sim" -e "key_sim" -e "simular tecla" -e "simulacao de tecla" _tools/*.py _tools/*.sh *.md 2>/dev/null | head -20
  echo "== helper_key / sim_key =="
  grep -Il -i -e "helper_key" -e "helper-key" -e "sim_key" -e "sim-key" _tools/*.py _tools/*.sh *.md minix/releasetools/* 2>/dev/null | head -20
  echo "== ohci/ehci (scripts e docs) =="
  grep -Il -i -e "ohci" -e "ehci" _tools/*.py _tools/*.sh *.md minix/releasetools/* 2>/dev/null | head -30
  echo "== usb_hid (fonte) =="
  grep -Il "usb_hid" minix/commands/girotron/*.c minix/commands/girotron_sonda/*.c minix/releasetools/* 2>/dev/null | head -20
} > "$O" 2>&1
echo "feito: $(wc -l < "$O") linhas"