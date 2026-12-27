#!/bin/sh
# Arranca o ensaio QEMU + despejo de RAM em segundo plano (setsid) para
# sobreviver ao fim da sessao wsl.exe.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1
setsid sh "$T/tmp-qemu-dump.sh" > /tmp/qemu-dump.log 2>&1 < /dev/null &
sleep 2
pgrep -a qemu-system-i386 | head -2
echo bg-lancado
