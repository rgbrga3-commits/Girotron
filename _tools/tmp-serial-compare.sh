#!/bin/sh
# Compara os registos serie dos ensaios: quantas linhas de rasto USB tem cada
# um e como termina. Se o rasto parar no mesmo instante em que o desktop
# prende, o problema e' do sistema (usbd/OHCI); se continuar, e' so' do desktop.
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results || exit 1
for NAME in devM devL devJ base1; do
    echo "== $NAME"
    ls -l "$NAME.serial.log" 2>/dev/null | awk '{print "bytes", $5}'
    echo -n "USBD-TRACE: "; grep -a -c 'USBD-TRACE' "$NAME.serial.log" 2>/dev/null
    echo -n "SUBMIT BULK: "; grep -a -c 'SUBMIT BULK' "$NAME.serial.log" 2>/dev/null
    echo -n "USB-HDC: "; grep -a -c 'USB-HDC' "$NAME.serial.log" 2>/dev/null
    tail -5 "$NAME.serial.log" 2>/dev/null
done
echo FIM-SERIE