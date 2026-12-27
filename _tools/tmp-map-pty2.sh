#!/bin/sh
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
T=$P/_tools
echo "=== telnetd/pty.c (referencia openpty) ==="
sed -n '1,140p' /root/minix-src/minix/commands/telnetd/pty.c 2>/dev/null | head -140
echo
echo "=== MAKEDEV na arvore: ptyp/ttyp ==="
grep -n "ptyp\|ttyp\|ptmx" /root/minix-src/minix/fs/mfs/MAKEDEV 2>/dev/null | head -20
grep -rn "ptyp0\|ttyp0" /root/obj.i386/destdir.i386/dev/MAKEDEV 2>/dev/null | head -10
echo
echo "=== imagem: nos pty/ttyp na RAM-root ==="
cd "$T" || exit 1
timeout 100 python3 Patch-GiroTron-MemoryModule.py --extract downloads/girotron-15b-llama2-final-menu7-model.img /tmp/pty-root.mfs >/dev/null 2>&1 || echo "extract falhou"
ls -l /tmp/pty-root.mfs 2>&1
python3 List-GiroTron-RamRoot.py /tmp/pty-root.mfs pty ttys 2>&1 | head -30
python3 tmp-dumpfile.py /tmp/pty-root.mfs dev/MAKEDEV /tmp/pty-makedev 2>&1
grep -n "ptyp\|ttyp" /tmp/pty-makedev 2>/dev/null | head -20
echo "=== service/pty presente? ==="
python3 List-GiroTron-RamRoot.py /tmp/pty-root.mfs service/pty service/tty 2>&1 | head -20
echo "=== FIM PTY MAP2 ==="
