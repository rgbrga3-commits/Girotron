#!/bin/sh
# Onde e' que o phys_bytes e o CHECK_MEM sao definidos/usados na arvore que
# produziu o kernel non-PAE?
S=/root/minix-nonpae-fix-ps2
echo "== definicoes de phys_bytes =="
grep -rn 'phys_bytes;' "$S/minix/include" "$S/sys/arch/i386/include" 2>/dev/null | head -8
echo "== CHECK_MEM / sys_privquery_mem no VM =="
grep -rn -e 'CHECK_MEM' -e 'sys_privquery_mem' "$S/minix/servers/vm/"*.c 2>/dev/null | head -15
echo "== pci_reserve no servico pci =="
grep -rn -e 'PCI_RESERVE' -e 'sys_privctl' "$S/minix/servers/pci/"*.c 2>/dev/null | head -20