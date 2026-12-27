#!/bin/sh
F=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-15b-rc.local
echo "=== todas as montagens no rc ==="
grep -n 'mount' "$F"
echo "=== arranque do desktop (eolita) no rc ==="
grep -n 'desktop\|/usr/bin/girotron\b\|girotron &' "$F" | head -20
echo "=== marcadores de etapa (boot_status GiroTron:) ==="
grep -n 'boot_status "GiroTron:' "$F" | head -40
