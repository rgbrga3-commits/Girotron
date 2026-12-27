#!/bin/sh
set -eu

MINIX_SRC=/root/minix-nonpae-fix-ps2
MINIX_OBJ=/root/obj.i386
TOOLDIR=/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64
DESTDIR=/root/obj.i386/destdir.i386
export DESTDIR
export HOST_SH=/usr/bin/sh
export BSHELL=/usr/bin/sh
export BUILDSEED=MINIX-3.3.0
export CONFIG_SHELL=/usr/bin/sh
export LC_ALL=C
export MACHINE=i386
export MACHINE_ARCH=i386
export MAKEFLAGS="-de -m $MINIX_SRC/share/mk MKOBJDIRS=yes"
MAKEOBJDIR='${.CURDIR:C,^/root/minix-nonpae-fix-ps2,/root/obj.i386,}'; export MAKEOBJDIR
export MKARZERO=yes
export MKATF=no
export MKGCC=yes
export MKINSTALLBOOT=no
export MKKYUA=no
export MKLIBCXX=no
export MKLIBSTDCXX=yes
export MKLLVM=no
export MKUNPRIVED=yes
export NETBSDSRCDIR=$MINIX_SRC
export RELEASEDIR=$MINIX_OBJ/releasedir
export TOOLDIR
export USETOOLS=yes
unset INFODIR LESSCHARSET MAKEOBJDIRPREFIX TERMINFO

exec "$TOOLDIR/bin/nbmake" "$@"
