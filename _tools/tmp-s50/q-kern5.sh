#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
echo '== marca GIROTRON no kernel da arvore =='
grep -rn 'init IPC enter' *.c *.h | head -5
echo '== strings do kernel do iso =='
strings /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s52/KERNEL.iso | grep -c 'init IPC enter'
echo '== strings do kernel nonpae (stripped /tmp/k.stripped) =='
strings /tmp/k.stripped | grep -c 'init IPC enter'
size /tmp/k.stripped 2>/dev/null