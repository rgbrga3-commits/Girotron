#!/bin/sh
H=/root/minix-nonpae-fix-ps2/minix/include/minix/ipc.h
echo "== struct mess_lsys_vm_map_phys =="
awk '/struct mess_lsys_vm_map_phys/{show=1} show{print; n++} n>9{exit}' "$H"
echo "== SELF =="
grep -rn '#define SELF' /root/minix-nonpae-fix-ps2/minix/include/ | head -3