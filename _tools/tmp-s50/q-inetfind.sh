#!/bin/bash
find /root/obj.i386-nonpae -maxdepth 6 -name inet -newermt '2026-12-25' 2>/dev/null | head
ls -la /root/obj.i386-nonpae | head -20
ls -la /root/obj.i386-nonpae/minix/net 2>/dev/null | head -20
ls -la /root/minix-nonpae-fix-ps2/minix/net/inet | head -20