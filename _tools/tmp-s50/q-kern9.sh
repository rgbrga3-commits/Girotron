#!/bin/bash
D=/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin
$D/i586-elf32-minix-strip -o /tmp/k2.stripped /root/obj.i386/minix/kernel/kernel
ls -l /tmp/k2.stripped
sha256sum /tmp/k2.stripped
$D/i586-elf32-minix-readelf -S /tmp/k2.stripped | sed -n '5,18p'