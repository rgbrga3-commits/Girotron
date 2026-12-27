#!/usr/bin/env python3
"""S49 (2026-12-24): e1000 -- ligar RCTL.BAM (aceitar broadcast).

Porque: o `e1000.c` so' liga `E1000_REG_RCTL_MPE` no arranque do hardware
(`e1000_init_hw`, perto da escrita de RAL/RAH) e **nunca** liga
`E1000_REG_RCTL_BAM` (bit 15 = aceitar tramas de broadcast), embora o bit
esteja definido em `e1000_reg.h`.  O DHCP responde ao DISCOVER com um
**broadcast** (`255.255.255.255:68`) -- o OFFER.  Sem BAM a placa (e o modelo
e1000 do QEMU) deita-o fora antes do anel de RX, e o `dhcpd` nunca o ve'
(no ensaio S48 o pcap mostrava 3 OFFER com checksums validos e o dhcpd
ficava em `Broadcast DHCP DISCOVER`/`Nothing more to do! Starting over...`).
Os drivers Realtek (`rtl8169.c:1226-1234` e `rtl8139.c:753-763`) ja' ligam
`RL_RCR_AB` -- por isso o mesmo kernel/dhcpd funciona com o Realtek (S44AG)
e nao com o e1000.

Idempotente (marca GT-S49).  Corre no WSL.
"""
import shutil
import sys
from pathlib import Path

SRC = Path("/root/minix-nonpae-fix-ps2/minix/drivers/net/e1000/e1000.c")
MARK = "GT-S49"
OLD = "    e1000_reg_set(e,   E1000_REG_RCTL,  E1000_REG_RCTL_MPE);\n"
NEW = ("    /*\n"
       "     * %s: BAM = aceitar broadcast.  Sem este bit o OFFER do DHCP\n"
       "     * (255.255.255.255:68) e' filtrado pela placa e o dhcpd nunca o\n"
       "     * ve' (o rtl8169/rtl8139 ja' ligam RL_RCR_AB; o e1000 nao).\n"
       "     */\n"
       "    e1000_reg_set(e,   E1000_REG_RCTL,  E1000_REG_RCTL_MPE |\n"
       "                    E1000_REG_RCTL_BAM);\n" % MARK)


def main():
    if not SRC.exists():
        raise SystemExit("nao encontrei %s" % SRC)
    text = SRC.read_text()
    if MARK in text:
        print("e1000.c ja' tem o %s; nada a fazer" % MARK)
        return 0
    if text.count(OLD) != 1:
        raise SystemExit("esperava 1 linha RCTL/MPE, achei %d" % text.count(OLD))
    bak = SRC.with_suffix(".c.orig-s49")
    if not bak.exists():
        shutil.copy2(SRC, bak)
        print("copia de seguranca:", bak)
    SRC.write_text(text.replace(OLD, NEW))
    print("e1000.c patched OK (%d bytes)" % SRC.stat().st_size)
    return 0


if __name__ == "__main__":
    sys.exit(main())
