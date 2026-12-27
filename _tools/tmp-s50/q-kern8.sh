#!/bin/bash
ls -d /root/obj* 2>/dev/null
echo '== kernels candidatos =='
for d in /root/obj*/minix/kernel/kernel /root/obj*/destdir*/usr/sbin/kernel; do [ -f "$d" ] && ls -l "$d"; done
echo '== arvore nonpae-src =='
ls -l /root/minix-src-nonpae/minix/kernel/Makefile 2>/dev/null
ls -l /root/minix-src-nonpae/minix/kernel/obj 2>/dev/null | head -5