#!/bin/sh
# Extrai o rc.local da RAM-root das imagens e mostra o que fazem com o som.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
cd "$T" || exit 1

for f in downloads/girotron-15b-eolita-noscan.img \
         downloads/girotron-15b-llama2-final-menu7-model.img; do
    echo "=== $f"
    rm -f /tmp/chk-root.mfs /tmp/chk-rc.local
    python3 Patch-GiroTron-MemoryModule.py --extract "$f" /tmp/chk-root.mfs \
        >/dev/null 2>&1 || { echo "extract falhou"; continue; }
    python3 Patch-GiroTron-RamRootFile.py --dump /tmp/chk-root.mfs \
        etc/rc.local /tmp/chk-rc.local >/dev/null 2>&1 ||
        echo "(--dump falhou)"
    ls -l /tmp/chk-rc.local 2>&1
    if [ -f /tmp/chk-rc.local ]; then
        echo "--- linhas com hdaudio/audio/mixer:"
        grep -n -e hdaudio -e HDAudio -e 'mknod.*audio' -e 'audio mixer' \
            /tmp/chk-rc.local | head -30
        echo "--- sha do rc.local:"
        sha256sum /tmp/chk-rc.local
    fi
done