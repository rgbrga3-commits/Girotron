#!/bin/sh
# Passo do ensaio interativo: envia UMA tecla por HMP, espera e captura.
# Uso: tmp-el-step.sh <tecla> <captura.ppm> [segundos]
# (as aspas do "sendkey ..." ficam dentro do ficheiro: a linha de comando
#  PowerShell->bash come as aspas se forem passadas como argumento)
set -u
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
key=$1
shot=$2
wait=${3:-4}
python3 tmp-hmp.py /tmp/el-mon.sock "sendkey $key" >/dev/null 2>&1
sleep "$wait"
python3 tmp-scrdump.py /tmp/el-qmp.sock "$shot" >/dev/null 2>&1
python3 PpmToPng.py "$shot" 2>&1 | tail -1