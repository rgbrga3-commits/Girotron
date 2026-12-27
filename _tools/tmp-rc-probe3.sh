#!/bin/sh
# Quem produz "Request 0x.. to RS failed" e quem devolve ESDEAD no RS?
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix || exit 1
echo "=== 'to RS failed' (libsys) ==="
grep -rn 'to RS failed' --include='*.c' --include='*.h' lib servers 2>/dev/null | head -10
echo "=== 'not alive' ==="
grep -rn 'not alive' --include='*.c' --include='*.h' lib servers 2>/dev/null | head -10
echo "=== ESDEAD no RS ==="
grep -rn 'ESDEAD' servers/rs/*.c lib/libsys/*.c 2>/dev/null | head -20
echo "=== RS_REQ_NEW / 0x700 ==="
grep -rn 'RS_REQ_NEW' lib servers 2>/dev/null | head -10
