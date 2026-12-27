#!/bin/sh
# Prova RS 215 no guest: copia do entregavel com default=6 (Shell) + /diag.sh injetado.
# O entregavel NAO e' tocado. Corre QEMU WSL (perfil HP) com HDA + e1000.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
SRC=$T/downloads/girotron-15b-llama2-final-menu7-model.img
TEST=/tmp/rs-test.img
ROOT=/tmp/rs-test-root.mfs
SER=/tmp/rsdiag.ser
SHOT=/tmp/rsdiag.ppm
QPORT=45551

echo "== copiar entregavel para imagem de teste =="
cp "$SRC" "$TEST"
python3 - "$TEST" <<'PY'
import sys
p = sys.argv[1]
data = open(p, "r+b")
data.seek(0)
blob = data.read()
n = blob.count(b"default=1")
print("ocorrencias default=1:", n)
if n < 1:
    raise SystemExit("default=1 nao encontrado; abortar")
i = blob.rindex(b"default=1")
data.seek(i + 8)
data.write(b"6")
data.close()
print("default=6 escrito")
PY

echo "== extrair RAM-root e injectar /diag.sh =="
cd "$T"
python3 Patch-GiroTron-MemoryModule.py --extract "$TEST" "$ROOT" >/dev/null
python3 Patch-GiroTron-RamRootFile.py --add "$ROOT" usr/bin/diag \
    "$T/tmp-rs-diag-guest.sh" /tmp/rs-test-root2.mfs 755
python3 Patch-GiroTron-MemoryModule.py --replace "$TEST" /tmp/rs-test-root2.mfs /tmp/rs-test-out.img >/dev/null
mv /tmp/rs-test-out.img "$TEST"
echo "imagem de teste pronta: $TEST"

pkill -x qemu-system-i386 2>/dev/null || true
sleep 1
rm -f "$SER" "$SHOT" /tmp/rsdiag.qlog

echo "== arrancar QEMU (timeout 240s) =="
timeout 240 qemu-system-i386 -name GiroTronCtrl -machine q35 -m 1024M -smp 4 \
  -vga std -device ati-vga -cpu Opteron_G5 \
  -drive file="$TEST",format=raw,if=ide,index=0,snapshot=on \
  -boot order=c,menu=off -accel tcg -device pci-ohci,id=ohci \
  -device intel-hda,id=hda0 -device hda-duplex,id=hda0d0,bus=hda0.0 \
  -device e1000,netdev=n0 -netdev user,id=n0 \
  -display none -serial file:"$SER" \
  -qmp tcp:127.0.0.1:$QPORT,server,nowait \
  -no-reboot -no-shutdown >/tmp/rsdiag.qlog 2>&1 &
QPID=$!
sleep 3
python3 "$T/tmp-qmp-type.py" $QPORT "$SHOT" 8 130 "root" "" "sh /usr/bin/diag" || true
sleep 2
kill $QPID 2>/dev/null || true
sleep 1

echo "== SERIE do guest (/dev/tty01) =="
cat "$SER" 2>/dev/null || echo "(serie vazia)"
echo "== SHOT =="
ls -l "$SHOT" 2>/dev/null || echo "(sem screendump)"
echo "== FIM =="
