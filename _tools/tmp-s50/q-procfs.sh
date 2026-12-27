#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/fs/procfs || exit 1
sed -n '70,120p' pid.c
echo '== como se monta o procfs no rc.local =='
grep -n 'procfs' /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-15b-rc.local | head -10