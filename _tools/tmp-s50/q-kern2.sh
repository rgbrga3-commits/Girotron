#!/bin/bash
D=/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin
ls $D | grep -i strip
K=/root/obj.i386-nonpae/minix/kernel/kernel
$D/i586-elf32-minix-strip -o /tmp/k.stripped $K
ls -l $K /tmp/k.stripped
sha256sum /tmp/k.stripped
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s52/KERNEL.iso