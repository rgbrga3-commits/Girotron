#!/bin/bash
echo '== cd/kernel dos builds =='
for d in /root/obj.i386/girotron-desktop-final-img/cd /root/obj.i386/girotron-img-final/cd /root/obj.i386/destdir.i386/usr/sbin; do
  ls -l $d/kernel 2>/dev/null
  sha256sum $d/kernel 2>/dev/null
done
echo '== sha do KERNEL do iso =='
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s52/KERNEL.iso