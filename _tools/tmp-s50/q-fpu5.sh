#!/bin/bash
ls -la /root/minix-src/obj/destdir.i386/include | head -20
echo '== procura fpu.h =='
find /root/minix-src/obj/destdir.i386/include -name 'fpu.h' | head
find /root/obj.i386-nonpae -maxdepth 3 -name 'machine' 2>/dev/null | head