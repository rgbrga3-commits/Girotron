#!/bin/bash
cd /root/minix-nonpae-fix-ps2/minix/kernel || exit 1
sed -n '278,340p' system.c