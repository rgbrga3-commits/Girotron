#!/bin/bash
ls -la /root/minix-src/obj/ 2>/dev/null | head
ls -la /root/minix-src/obj/destdir.i386 2>/dev/null | head
ls -la /root/minix-src/obj/destdir.i386/usr 2>/dev/null | head
find /root -maxdepth 4 -type d -name 'destdir*' 2>/dev/null | head