#!/bin/sh
# Escreve `sonda` no console do GiroTron (terminal ja' aberto) e executa.
# A interface processa as teclas devagar (TCG): 2 s por tecla.
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
send() {
    python3 tmp-hmp.py /tmp/sr2-mon.sock "sendkey $1" >/dev/null 2>&1
}
for k in s o n d a; do
    send "$k"
    sleep 2
done
python3 tmp-scrdump.py /tmp/sr2-qmp.sock /tmp/live-6.ppm >/dev/null 2>&1
send ret
sleep 10
python3 tmp-scrdump.py /tmp/sr2-qmp.sock /tmp/live-7.ppm >/dev/null 2>&1
sleep 5
python3 tmp-scrdump.py /tmp/sr2-qmp.sock /tmp/live-8.ppm >/dev/null 2>&1
python3 PpmToPng.py /tmp/live-6.ppm /tmp/live-7.ppm /tmp/live-8.ppm 2>&1 | tail -3
cp /tmp/live-6.png /tmp/live-7.png /tmp/live-8.png test-results/
echo feito