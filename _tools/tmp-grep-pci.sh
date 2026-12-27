#!/bin/sh
# O que faz o pci_reserve deste ramo? (o mapeamento do BAR0 falha porque o
# range nao aparece nas privilegios do chamador).
S=/root/minix-nonpae-fix-ps2/minix/drivers/bus/pci/pci.c
awk '/do_reserve\(/{show=1} show{print; n++} n>34{exit}' "$S"