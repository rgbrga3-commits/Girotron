#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/fs/procfs || exit 1
sed -n '1,120p' main.c