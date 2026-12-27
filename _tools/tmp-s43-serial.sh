#!/bin/sh
# Mostra o que o ensaio S43 escreveu no serial (/tmp/s43.ser).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
N=${1:-40000}
tail -c "$N" /tmp/s43.ser | tr -d '\000' | grep -a -E \
    'rede:|S43|estado:|driver|comando:|inet |ifconfig|dhcpd|SEM|CONFIGURADO|lock' \
    | tail -n 40