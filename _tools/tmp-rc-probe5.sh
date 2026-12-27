#!/bin/sh
echo "=== /root ==="
ls /root 2>/dev/null | head -20
echo "=== arvore real: minix/servers ==="
ls /root/minix-nonpae-fix-ps2/minix/ 2>/dev/null | head -20
echo "=== 'RS failed' na arvore real ==="
grep -rn 'RS failed' --include='*.c' /root/minix-nonpae-fix-ps2/minix/lib /root/minix-nonpae-fix-ps2/minix/servers 2>/dev/null | head -10
echo "=== ESDEAD na arvore real (rs) ==="
grep -rn 'ESDEAD' /root/minix-nonpae-fix-ps2/minix/servers/rs/*.c 2>/dev/null | head -20
echo "=== e' o mesmo que o do Windows? ==="
diff -q /root/minix-nonpae-fix-ps2/minix/commands/devmand/main.c /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/devmand/main.c 2>&1 | head -3
