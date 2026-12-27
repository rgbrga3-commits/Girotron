#!/bin/sh
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-15b-rc.local
N=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-netinit.sh
echo "=== como o rc.local arranca drivers de rede (forma provada) ==="
grep -n -e 'rtl8169' -e 'e1000' -e 'virtio_net' -e 'rtl8139' "$F" | head -20
echo "=== 'service up' no rc.local (amostra) ==="
grep -n 'service up' "$F" | head -25
echo "=== netinit: linhas com -label ==="
grep -n -- '-label' "$N" | head -20
