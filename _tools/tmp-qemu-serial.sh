#!/bin/sh
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
sh "$T/tmp-qemu-run.sh" "$T/downloads/girotron-15b-llama2-final-menu7-model.img" 1024 85 >/tmp/qrun.out 2>&1
echo "=== qemu: $(cat /tmp/qrun.out | tr '\n' ' ') ==="
echo "=== SERIE: HDAudio / devman / procfs / RS ==="
grep -n -e HDAudio -e devmand -e procfs -e 'endpoint is not alive' -e 'service up' -e 'RS failed' /tmp/qshot.ser 2>/dev/null | head -40
echo "=== SERIE: primeiras/ultimas linhas ==="
wc -l /tmp/qshot.ser 2>/dev/null
head -5 /tmp/qshot.ser 2>/dev/null
