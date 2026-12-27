#!/bin/sh
# Verificacao de sintaxe do girotron_desktop.c na arvore do MINIX (compilador cruzado).
set -eu
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
S=/root/minix-src
O=/root/obj.i386
T=$O/tooldir.$(uname -s)-$(uname -r)-$(uname -m)
D=$O/destdir.i386
python3 "$P/_tools/tmp-strip-cr.py" "$P/minix/commands/girotron/girotron_desktop.c" >/dev/null 2>&1 || true
cp "$P"/minix/commands/girotron/*.c "$P"/minix/commands/girotron/*.h \
   "$P"/minix/commands/girotron/Makefile "$S/minix/commands/girotron/"
cd "$S/minix/commands/girotron"
"$T/bin/i586-elf32-minix-gcc" -O2 -std=gnu99 -DGIROTRON_MINIX_IPC \
  -I"$S/minix/servers/pm" --sysroot="$D" -fsyntax-only girotron_desktop.c \
  && echo "SINTAXE-OK"
