#!/bin/sh
# Ensaio S43 completo: arranca com NIC e1000, abre o Terminal pelo dock,
# corre `inet` e recolhe o eco do netinit no serial (/dev/tty00).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
NIC=${1:-e1000}
sh tmp-qemu-eolita-s43.sh "$T/downloads/girotron-15b-llama2-final-menu7-model.img" "$NIC" \
    2>&1 | tail -n 2
echo "== abrir o Terminal (esc + 6 tabs + ret + ret) =="
STEP_SLEEP=2.2 python3 tmp-qmp-keys.py 5582 test-results/s43g \
    esc,tab,tab,tab,tab,tab,tab,ret,ret,sleep:3 2>&1 | tail -n 2
python3 PpmToPng.py test-results/s43g-9.ppm
echo "== correr inet =="
python3 tmp-qmp-line.py 5582 test-results/s43h.ppm "inet" 0.8 2>&1 | tail -n 2
python3 PpmToPng.py test-results/s43h.ppm
echo "== esperar 100 s pela rede =="
sleep 100
python3 tmp-qmp-shot.py test-results/s43i.ppm 5582 >/dev/null
python3 PpmToPng.py test-results/s43i.ppm
echo "== eco do netinit no serial =="
grep -a "^rede:" /tmp/s43.ser | tail -n 20
echo s43-run-fim