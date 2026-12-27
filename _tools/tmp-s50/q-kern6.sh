#!/bin/bash
D=/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin
I=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s52/KERNEL.iso
echo '== ISO =='
$D/i586-elf32-minix-readelf -S $I | sed -n '1,40p'
echo '== NONPAE strip =='
$D/i586-elf32-minix-readelf -S /tmp/k.stripped | sed -n '1,40p'