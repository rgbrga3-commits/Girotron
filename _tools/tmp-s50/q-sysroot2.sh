#!/bin/bash
ls -l /root/minix-src/obj/destdir.i386/usr/include/machine/fpu.h 2>/dev/null
ls -ld /root/minix-src/obj/destdir.i386/usr/include/machine 2>/dev/null
grep -n 'FPU_XSAVE_SIZE' /root/minix-src/obj/destdir.i386/usr/include/machine/fpu.h 2>/dev/null | head -3
ls /root/minix-src/obj/destdir.i386/usr/include 2>/dev/null | head -5