#!/bin/sh
# Teste da correccao do leitor de entrada (filho reabre dispositivos):
# perfil HP EliteDesk 705 G1 / Radeon R7, entrada 1, screendump QMP no WSL.
# Prova: desktop visivel + TAB/RIGHT e rato produzem mudanca visivel.
exec >>/tmp/qtest-input.log 2>&1
set -u
echo "== INICIO $(date) =="
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG="$T/downloads/girotron-15b-llama2-final-menu7-model.img"
SER=/tmp/qtest-input.ser
rm -f "$SER" /tmp/qtest-input*.ppm /tmp/qtest-input.qlog
pkill -x qemu-system-i386 2>/dev/null || true
sleep 1
trap 'pkill -x qemu-system-i386 2>/dev/null; echo "== FIM $(date) =="' EXIT INT TERM

echo "== QEMU a nascer (perfil HP EliteDesk 705 G1 / Radeon R7) =="
qemu-system-i386 -name GiroTronHP705G1 \
  -machine q35 -m 1024M -smp 4 -cpu Opteron_G5 \
  -vga none -device ati-vga \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:"$SER" \
  -qmp tcp:127.0.0.1:4444,server,nowait -no-reboot -no-shutdown \
  >/tmp/qtest-input.qlog 2>&1 &
QPID=$!
echo "QEMU pid=$QPID"

i=0
while [ "$i" -lt 20 ]; do
  python3 -c "import socket;s=socket.create_connection(('127.0.0.1',4444),1);s.close()" 2>/dev/null && break
  i=$((i + 1)); sleep 1
done
echo "QMP pronto apos ${i}s"

echo "== a esperar pelo desktop (~110 s) =="
sleep 110

echo "== captura ANTES (screendump) =="
python3 "$T/tmp-qmp-shot.py" /tmp/qtest-input-antes.ppm 4444
echo "rc-captura-antes=$?"

echo "== injecao de teclado (TAB, RIGHT) e rato (400,300) =="
STEP_SLEEP=2 python3 "$T/tmp-qmp-keys.py" 4444 /tmp/qtest-input-tecla tab,right
echo "rc-teclas=$?"
python3 "$T/tmp-qmp-mouse.py" 4444 400 300
echo "rc-rato=$?"

echo "== captura DEPOIS (screendump) =="
sleep 2
python3 "$T/tmp-qmp-shot.py" /tmp/qtest-input-depois.ppm 4444
echo "rc-captura-depois=$?"

echo "== analise dos ecras =="
cd "$T"
python3 analyze_ppm.py /tmp/qtest-input-antes.ppm | tail -4
python3 analyze_ppm.py /tmp/qtest-input-depois.ppm | tail -4
if cmp -s /tmp/qtest-input-antes.ppm /tmp/qtest-input-depois.ppm; then
  echo "RESULTADO: ECRAS IGUAIS (sem reacao ao input!)"
else
  echo "RESULTADO: ECRAS DIFERENTES (input produziu mudanca visivel)"
fi

echo "== serie: entrada/USBD/pckbd =="
grep -n -i -e kbdmux -e mousemux -e "leitor de entrada" -e "USBD: EHCI companion" \
  -e "forced host controller" -e "PS/2 emulation" -e "launching desktop" \
  -e "HDAudio ativo" "$SER" | head -25
echo "== stdout do QEMU (primeiras 5 linhas nao-CPUID) =="
grep -v CPUID /tmp/qtest-input.qlog | head -5
