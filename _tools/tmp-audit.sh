#!/bin/sh
# Auditoria: compara o que a eolita-noscan tem (particoes HD, audio) e a
# referencia nao tem, dentro da RAM-root.
set -eu
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
D=$T/downloads
cd "$T"
for n in girotron-15b-eolita-noscan girotron-15b-hid-proof-ohci-interrupt-idle-v1-smpOK-mouseOK; do
    echo "==== $n"
    python3 Patch-GiroTron-MemoryModule.py --extract "$D/$n.img" "/tmp/$n.mfs" >/dev/null 2>&1
    echo "-- /service"
    python3 List-GiroTron-RamRoot.py "/tmp/$n.mfs" /service 2>&1 | head -40
    echo "-- audio/hda"
    python3 List-GiroTron-RamRoot.py "/tmp/$n.mfs" 2>&1 | grep -i -e hda -e audio -e pcm -e sb16 -e ac97 | head -20
    echo "-- rc.local"
    python3 List-GiroTron-RamRoot.py "/tmp/$n.mfs" rc.local 2>&1 | head -5
done
