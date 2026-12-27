#!/bin/sh
set -eu
F=/root/minix-src/sys/arch/i386/stand/lib/bootmenu.c
sed -n '400,500p' "$F"