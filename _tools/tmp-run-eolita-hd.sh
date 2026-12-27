#!/bin/sh
# Arranca o teste do Eolita (PS1/PS2) destacado da sessao WSL.
#
# O QEMU termina com SIGHUP quando a consola WSL fecha, pelo que o teste corre
# em `setsid` (sessao propria) e escreve o log em /tmp/eolita-hd.log.
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
for pid in $(ps -eo pid,comm | awk '$2 ~ /^qemu-system/ {print $1}'); do
    kill -9 "$pid" 2>/dev/null || true
done
for pid in $(ps -eo pid,comm | awk '$2 == "python3" {print $1}'); do
    kill -9 "$pid" 2>/dev/null || true
done
sleep 2
rm -f /tmp/eolita-hd.log
setsid nohup python3 -u Test-GiroTron-Eolita-FatNtfs.py \
    /tmp/girotron-15b-audio-diag.img hd > /tmp/eolita-hd.log 2>&1 < /dev/null &
sleep 5
echo "teste lancado; log: /tmp/eolita-hd.log"