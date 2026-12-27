#!/bin/sh
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
sh "$T/tmp-qemu-run.sh" "$T/downloads/girotron-15b-llama2-final-menu7-model.img" 1024 85 >/tmp/q2.out 2>&1
echo "=== ECRAS (video) ==="
tail -3 /tmp/q2.out
echo "=== SERIE: arranque/HDAudio/procfs/RS ==="
grep -n -e HDAudio -e 'ETAPA PROC' -e 'service up' -e 'desktop' /tmp/qshot.ser 2>/dev/null | head -25
echo "=== CONTEUDO INSTALADO NA IMAGEM (netinit) ==="
cd "$T" || exit 1
python3 Patch-GiroTron-MemoryModule.py --extract \
    "$T/downloads/girotron-15b-llama2-final-menu7-model.img" /tmp/final-root.mfs >/dev/null 2>&1
echo "linhas 'ETAPA PROC' no netinit da imagem: $(strings -n 6 /tmp/final-root.mfs | grep -c 'ETAPA PROC')"
echo "labels inventados que restam: $(strings -n 6 /tmp/final-root.mfs | grep -c '_0\" -args instance\|audio_0')"
echo "=== som: try_start presente no desktop da imagem ==="
strings -n 6 /tmp/final-root.mfs | grep -c 'try_start'
