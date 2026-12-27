#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
echo "=== PTY no guest (binarios/servicos) ==="
ls -l "$P/_tools/downloads/girotron-15b-eolita-noscan.img" 2>&1 | head -3
echo "--- arvore MINIX: pty ---"
find /root/minix-src/minix -maxdepth 4 -iname "*pty*" 2>/dev/null | head -40
echo "--- openpty/forkpty/posix_openpt ---"
grep -rn "openpty\|forkpty\|posix_openpt\|grantpt\|unlockpt\|ptsname" /root/minix-src/minix/include /root/minix-src/lib/libc 2>/dev/null | head -30
echo
echo "=== servico pty no system.conf ==="
grep -n "service pty" -A 8 /root/minix-src/etc/system.conf 2>/dev/null | head -30
grep -rn "service pty" /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools 2>/dev/null | head -10
echo
echo "=== telnetd/login como referencia (pty_mclick etc) ==="
grep -rn "pty" /root/minix-src/minix/servers/tty 2>/dev/null | head -20
ls /root/minix-src/minix/drivers/tty 2>/dev/null | head -20
echo "=== FIM PTY MAP ==="
