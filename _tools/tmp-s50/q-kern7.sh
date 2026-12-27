#!/bin/bash
for f in /root/minix-src/minix/kernel/obj/kernel /root/minix-src/obj/minix/kernel/kernel; do
  ls -l $f 2>/dev/null; sha256sum $f 2>/dev/null
done
echo '== iso =='
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s52/KERNEL.iso
ls -l /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s52/KERNEL.iso
echo '== arvores =='
ls -d /root/minix-* /root/minix-src 2>/dev/null