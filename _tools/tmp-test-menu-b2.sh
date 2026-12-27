#!/bin/sh
# Teste em PRIMEIRO PLANO (sem setsid): perfil HP EliteDesk 705 G1, entrada 1.
# Log desde a primeira linha: exec >>/tmp/qtest2.log 2>&1
exec >>/tmp/qtest2.log 2>&1
set -u
echo "== INICIO $(date) =="
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG="$T/downloads/girotron-15b-llama2-final-menu7-model.img"
SER=/tmp/qtest2.ser
rm -f "$SER" /tmp/qtest2*.ppm /tmp/qtest2.qlog
pkill -x qemu-system-i386 2>/dev/null || true
sleep 1

echo "== QEMU pid a nascer =="
qemu-system-i386 -name "Computador: HP EliteDesk 705 G1, BIOS de 2014 e Radeon R7" \
  -machine q35 -m 1024M -smp 4 -cpu Opteron_G5 \
  -vga none -device ati-vga \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:"$SER" \
  -qmp tcp:127.0.0.1:4444,server,nowait -no-reboot -no-shutdown \
  >/tmp/qtest2.qlog 2>&1 &
QPID=$!
echo "QEMU pid=$QPID"

i=0
while [ "$i" -lt 20 ]; do
  python3 -c "import socket;s=socket.create_connection(('127.0.0.1',4444),1);s.close()" 2>/dev/null && break
  i=$((i + 1)); sleep 1
done
echo "QMP pronto apos ${i}s"

echo "== a esperar pelo desktop (~100 s) =="
sleep 100

echo "== captura antes =="
python3 "$T/tmp-qmp-shot.py" 4444 /tmp/qtest2-antes.ppm 2>&1 | tail -3

echo "== injecao de teclado (TAB) e rato (mover) =="
STEP_SLEEP=2 python3 "$T/tmp-qmp-keys.py" 4444 /tmp/qtest2-tecla tab,right 2>&1 | tail -8
python3 "$T/tmp-qmp-mouse.py" 4444 400 300 2>&1 | tail -5

echo "== captura depois =="
sleep 2
python3 "$T/tmp-qmp-shot.py" 4444 /tmp/qtest2-depois.ppm 2>&1 | tail -3

pkill -x qemu-system-i386 2>/dev/null || kill "$QPID" 2>/dev/null || true
wait "$QPID" 2>/dev/null || true

echo "== analise dos ecras =="
cd "$T"
python3 analyze_ppm.py /tmp/qtest2-antes.ppm 2>&1 | tail -4
python3 analyze_ppm.py /tmp/qtest2-depois.ppm 2>&1 | tail -4
if [ -f /tmp/qtest2-antes.ppm ] && [ -f /tmp/qtest2-depois.ppm ]; then
  if cmp -s /tmp/qtest2-antes.ppm /tmp/qtest2-depois.ppm; then
    echo "ECRAS IGUAIS (sem reacao ao input!)"
  else
    echo "ECRAS DIFERENTES (input produziu mudanca visivel)"
  fi
fi

echo "== serie: entrada/USBD/pckbd =="
grep -n -i -e kbdmux -e mousemux -e "USBD: EHCI companion" -e "forced host controller" \
  -e "PS/2 emulation" -e "launching desktop" -e "HDAudio ativo" "$SER" 2>/dev/null | head -25
echo "== FIM $(date) =="
