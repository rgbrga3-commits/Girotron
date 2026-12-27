#!/bin/sh
# Teste da imagem reconstruida (menu opcao B) no perfil HP EliteDesk 705 G1:
# q35, Opteron_G5, ati-vga, pci-ohci, 1 GiB. Arranque pela entrada 1
# (default=1: ehci+ohci legacy=1). Prova: desktop visivel + teclado/rato vivos
# (injecao QMP com mudanca visivel no ecra) + linhas da serie.
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG="$T/downloads/girotron-15b-llama2-final-menu7-model.img"
SER=/tmp/qtest.ser
rm -f "$SER" /tmp/qtest*.ppm /tmp/qtest.qlog
pkill -x qemu-system-i386 2>/dev/null || true
sleep 1

qemu-system-i386 -name "Computador: HP EliteDesk 705 G1, BIOS de 2014 e Radeon R7" \
  -machine q35 -m 1024M -smp 4 -cpu Opteron_G5 \
  -vga none -device ati-vga \
  -drive file="$IMG",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -display none -serial file:"$SER" \
  -qmp tcp:127.0.0.1:4444,server,nowait -no-reboot -no-shutdown \
  >/tmp/qtest.qlog 2>&1 &
QPID=$!
echo "QEMU pid=$QPID"

# espera o socket QMP
i=0
while [ "$i" -lt 20 ]; do
  python3 -c "import socket;s=socket.create_connection(('127.0.0.1',4444),1);s.close()" 2>/dev/null && break
  i=$((i + 1)); sleep 1
done

echo "== a esperar pelo desktop (~100 s) =="
sleep 100

echo "== captura antes =="
python3 "$T/tmp-qmp-shot.py" 4444 /tmp/qtest-antes.ppm 2>&1 | tail -2

echo "== injecao de teclado (TAB) e rato (mover) =="
STEP_SLEEP=2 python3 "$T/tmp-qmp-keys.py" 4444 /tmp/qtest-tecla tab,right 2>&1 | tail -6
python3 "$T/tmp-qmp-mouse.py" 4444 400 300 2>&1 | tail -4

echo "== captura depois =="
sleep 2
python3 "$T/tmp-qmp-shot.py" 4444 /tmp/qtest-depois.ppm 2>&1 | tail -2

pkill -x qemu-system-i386 2>/dev/null || kill "$QPID" 2>/dev/null || true
wait "$QPID" 2>/dev/null || true

echo "== analise dos ecras =="
cd "$T"
python3 analyze_ppm.py /tmp/qtest-antes.ppm 2>&1 | tail -4
python3 analyze_ppm.py /tmp/qtest-depois.ppm 2>&1 | tail -4
if [ -f /tmp/qtest-antes.ppm ] && [ -f /tmp/qtest-depois.ppm ]; then
  A=$(md5sum /tmp/qtest-antes.ppm | cut -d' ' -f1)
  B=$(md5sum /tmp/qtest-depois.ppm | cut -d' ' -f1)
  if [ "$A" = "$B" ]; then echo "ECRAS IGUAIS (sem reacao ao input!)"; else echo "ECRAS DIFERENTES (input produziu mudanca visivel)"; fi
fi

echo "== serie: entrada/USBD/pckbd =="
grep -n -i -e kbdmux -e mousemux -e "USBD: EHCI companion" -e "forced host controller" \
  -e "PS/2 emulation" -e "launching desktop" -e "HDAudio ativo" "$SER" 2>/dev/null | head -25
echo "== FIM =="
