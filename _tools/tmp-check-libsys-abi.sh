#!/bin/sh
# A libsys do destdir esta' compilada com a ABI PAE ou non-PAE? Desmonta-se
# vm_map_phys e sys_privquery_mem e ve-se os deslocamentos usados na mensagem:
# com phys_bytes=8 os campos ficam 4 bytes mais adiante.
L=/root/obj.i386/destdir.i386/usr/lib/libsys.a
O=/root/obj.i386/tooldir.Linux-4.4.0-19041-Microsoft-x86_64/bin/i586-elf32-minix-objdump
"$O" -d "$L" 2>/dev/null | awk '
/^[0-9a-f]+ <vm_map_phys>:/{show=1}
/^[0-9a-f]+ <sys_privquery_mem>:/{show=1}
show{print; n++}
/^$/{if(show){show=0; print "----"}}
n>90{exit}' | head -100