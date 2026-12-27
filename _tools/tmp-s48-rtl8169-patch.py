#!/usr/bin/env python3
"""S48 (2026-12-24): patch ao rtl8169.c na arvore non-PAE do WSL.

Idempotente (marca GT-S48).  Corre com o python do WSL:

  wsl -d GiroTronUbuntu2204 -- python3 /mnt/c/.../_tools/tmp-s48-rtl8169-patch.py

O que muda e porque:

1. DIAGNOSTICO (no HP o rtl8169 nao diz NADA):
   O printf de um driver vai para o /dev/log -> syslogd -> /var/log/messages
   (provado no S48: "e1000#0: Intel PRO/1000 MT Desktop Adapter ..." la esta,
   etiqueta "minix kernel").  O rtl8169 original tem TUDO o que diz respeito
   a' placa dentro de `#if VERBOSE` (0): no HP nao se distingue "nao achou a
   placa" de "achou e ficou preso".  Passam a ser impressos SEMPRE: vid/did/
   slot, bar0/bar1/irq, modo (I/O ou MMIO), modelo, MAC, DL_CONF recebido /
   ENXIO / init concluido.

2. BAR (provavel culpado no HP EliteDesk 705 G1, Realtek 8168 10ec:8168):
   o driver fazia `bar = pci_attr_r32(devind, PCI_BAR) & 0xffffffe0` e
   `if (bar < 0x400) panic(...)` -- assumia SEMPRE BAR0 em portas de I/O.
   Num 8168 o BAR0 pode vir em memoria (MMIO): os inb/outb nunca tocavam na
   placa (e o panic matava o driver).  Agora: BAR0 bit0=1 -> I/O; BAR0 != 0
   -> MMIO (vm_map_phys + ponteiro); BAR0 vazio -> BAR1.  As portas passam a
   u32_t: um BAR MMIO nao cabe em 16 bits.

3. SIGTERM (o exit() que nao sai):
   sef_cb_signal_handler(SIGTERM) chamava exit(0) -> sef_exit() -> sys_exit()
   -> o kernel NEGA (ECALLDENIED: /etc/system.conf.d/rtl8169 nao tem EXIT no
   `system` e o /bin/service nao conhece esse nome -- ver system_tab[] em
   minix/commands/service/parse.c) -> sef_exit imprime "Warning: system
   service N couldn't exit" e fica em `for(;;) {}` a queimar CPU na prioridade
   do driver.  Foi o "SYSTEM: denied request 53 from 163952" do S48 (pedido
   53 = SYS_EXIT = KERNEL_CALL+53).  Cada `service down` de um driver de rede
   custava 2 s de sistema parado ate' ao SIGKILL do RS (rs/request.c:
   r_stop_tm > 2*RS_DELTA_T -> crash_service).  Aqui o handler so' reinicia a
   placa e VOLTA: o SEF retoma o receive e o RS mata o servico com SIGKILL.
"""
import re
import shutil
import sys
from pathlib import Path

SRC = Path("/root/minix-nonpae-fix-ps2/minix/drivers/net/rtl8169/rtl8169.c")
MARK = "GT-S48"


def sub1(text, old, new, what):
    """Substitui old->new exactamente uma vez (senao aborta)."""
    n = text.count(old)
    if n != 1:
        raise SystemExit("patch %s: esperava 1 ocorrencia, achei %d" % (what, n))
    return text.replace(old, new)



def main():
    if not SRC.exists():
        raise SystemExit("nao encontrei %s" % SRC)
    text = SRC.read_text()
    if MARK in text:
        print("rtl8169.c ja' tem o patch %s; nada a fazer" % MARK)
        return 0
    bak = SRC.with_suffix(".c.orig-s48")
    if not bak.exists():
        shutil.copy2(SRC, bak)
        print("copia de seguranca:", bak)

    # ---- 1. includes -----------------------------------------------------
    text = sub1(
        text,
        "#include <sys/types.h>\n#include <assert.h>\n#include <unistd.h>\n",
        "#include <sys/types.h>\n#include <assert.h>\n#include <unistd.h>\n"
        "#include <sys/mman.h>\t/* %s: MAP_FAILED (vm_map_phys) */\n"
        "#include <minix/vm.h>\t/* %s: vm_map_phys (BAR em MMIO) */\n"
        % (MARK, MARK),
        "includes",
    )

    # ---- 2. port_t -> u32_t (o BAR MMIO nao cabe em 16 bits) -------------
    text = re.sub(r"\bport_t\b", "u32_t", text)
    text = sub1(text, "static void mdio_write(u16_t port, int regaddr, int value)",
                "static void mdio_write(u32_t port, int regaddr, int value)",
                "mdio_write")
    text = sub1(text, "static int mdio_read(u16_t port, int regaddr)",
                "static int mdio_read(u32_t port, int regaddr)", "mdio_read")

    # ---- 3. mmio: globais + wrappers de leitura --------------------------
    old_in = (
        "#define rl_inb(port, offset)\t(my_inb((port) + (offset)))\n"
        "#define rl_inw(port, offset)\t(my_inw((port) + (offset)))\n"
        "#define rl_inl(port, offset)\t(my_inl((port) + (offset)))\n"
    )
    new_in = (
        "/*\n"
        " * %s (2026-12-24): o driver original so' falava portas de I/O.\n"
        " * re_mmio != NULL -> registos em memoria (BAR mapeado com vm_map_phys\n"
        " * em rl_probe); re_mmio == NULL -> inb/outb como antes.  As portas sao\n"
        " * u32_t: um BAR MMIO nao cabe em 16 bits.\n"
        " */\n"
        "static u8_t *re_mmio = NULL;\t/* %s: BAR de registos em MMIO */\n"
        "\n"
        "static unsigned re_inb(u32_t port, u32_t offset)\n"
        "{\n"
        "\tif (re_mmio != NULL)\n"
        "\t\treturn (unsigned) *(volatile u8_t *) (re_mmio + offset);\n"
        "\treturn my_inb((u16_t) (port + offset));\n"
        "}\n"
        "static unsigned re_inw(u32_t port, u32_t offset)\n"
        "{\n"
        "\tif (re_mmio != NULL)\n"
        "\t\treturn (unsigned) *(volatile u16_t *) (re_mmio + offset);\n"
        "\treturn my_inw((u16_t) (port + offset));\n"
        "}\n"
        "static unsigned re_inl(u32_t port, u32_t offset)\n"
        "{\n"
        "\tif (re_mmio != NULL)\n"
        "\t\treturn *(volatile u32_t *) (re_mmio + offset);\n"
        "\treturn my_inl((u16_t) (port + offset));\n"
        "}\n"
        "#define rl_inb(port, offset)\t(re_inb((port), (offset)))\n"
        "#define rl_inw(port, offset)\t(re_inw((port), (offset)))\n"
        "#define rl_inl(port, offset)\t(re_inl((port), (offset)))\n"
        % (MARK, MARK)
    )
    text = sub1(text, old_in, new_in, "rl_in*")

    # ---- 4. mmio: wrappers de escrita ------------------------------------
    old_out = (
        "#define rl_outb(port, offset, value)\t(my_outb((port) + (offset), (value)))\n"
        "#define rl_outw(port, offset, value)\t(my_outw((port) + (offset), (value)))\n"
        "#define rl_outl(port, offset, value)\t(my_outl((port) + (offset), (value)))\n"
    )
    new_out = (
        "static void re_outb(u32_t port, u32_t offset, u8_t value)\n"
        "{\n"
        "\tif (re_mmio != NULL)\n"
        "\t\t*(volatile u8_t *) (re_mmio + offset) = value;\n"
        "\telse\n"
        "\t\tmy_outb((u16_t) (port + offset), value);\n"
        "}\n"
        "static void re_outw(u32_t port, u32_t offset, u16_t value)\n"
        "{\n"
        "\tif (re_mmio != NULL)\n"
        "\t\t*(volatile u16_t *) (re_mmio + offset) = value;\n"
        "\telse\n"
        "\t\tmy_outw((u16_t) (port + offset), value);\n"
        "}\n"
        "static void re_outl(u32_t port, u32_t offset, u32_t value)\n"
        "{\n"
        "\tif (re_mmio != NULL)\n"
        "\t\t*(volatile u32_t *) (re_mmio + offset) = value;\n"
        "\telse\n"
        "\t\tmy_outl((u16_t) (port + offset), value);\n"
        "}\n"
        "#define rl_outb(port, offset, value)\t(re_outb((port), (offset), (value)))\n"
        "#define rl_outw(port, offset, value)\t(re_outw((port), (offset), (value)))\n"
        "#define rl_outl(port, offset, value)\t(re_outl((port), (offset), (value)))\n"
    )

    # ---- 5. rl_probe: dname fora do VERBOSE, BAR I/O ou MMIO + prints ---
    text = sub1(
        text,
        "\tu8_t ilr;\n#if VERBOSE\n\tchar *dname;\n#endif\n",
        "\tu8_t ilr;\n\tchar *dname;\t/* %s: tambem fora do VERBOSE */\n" % MARK,
        "dname",
    )
    old_bar = (
        "#if VERBOSE\n"
        "\tdname = pci_dev_name(vid, did);\n"
        "\tif (!dname)\n"
        "\t\tdname = \"unknown device\";\n"
        "\tprintf(\"%s: \", rep->re_name);\n"
        "\tprintf(\"%s (%x/%x) at %s\\n\", dname, vid, did, pci_slot_name(devind));\n"
        "#endif\n"
        "\n"
        "\tpci_reserve(devind);\n"
        "\tbar = pci_attr_r32(devind, PCI_BAR) & 0xffffffe0;\n"
        "\tif (bar < 0x400) {\n"
        "\t\tpanic(\"base address is not properly configured\");\n"
        "\t}\n"
        "\trep->re_base_port = bar;\n"
        "\n"
        "\tilr = pci_attr_r8(devind, PCI_ILR);\n"
        "\trep->re_irq = ilr;\n"
    )
    new_bar = (
        "\tdname = pci_dev_name(vid, did);\n"
        "\tif (dname == NULL)\n"
        "\t\tdname = \"desconhecido\";\n"
        "\n"
        "\tpci_reserve(devind);\n"
        "\t/*\n"
        "\t * %s: o original assumia SEMPRE BAR0 em I/O e fazia panic se\n"
        "\t * fosse < 0x400.  Num 8168 (HP EliteDesk 705 G1) o BAR pode vir em\n"
        "\t * memoria: BAR0 bit0=1 -> I/O; BAR0 != 0 -> MMIO (vm_map_phys);\n"
        "\t * BAR0 vazio -> BAR1 com a mesma regra.\n"
        "\t */\n"
        "\tbar = pci_attr_r32(devind, PCI_BAR);\n"
        "\tprintf(\"%%s: %%s %%04x/%%04x em %%s bar0=0x%%08lx bar1=0x%%08lx irq=%%d\\n\",\n"
        "\t\trep->re_name, dname, vid, did, pci_slot_name(devind),\n"
        "\t\t(unsigned long) bar,\n"
        "\t\t(unsigned long) pci_attr_r32(devind, PCI_BAR + 4),\n"
        "\t\t(int) pci_attr_r8(devind, PCI_ILR));\n"
        "\tif (bar == 0)\n"
        "\t\tbar = pci_attr_r32(devind, PCI_BAR + 4);\n"
        "\tif (bar == 0) {\n"
        "\t\tprintf(\"%%s: sem BAR utilizavel\\n\", rep->re_name);\n"
        "\t\treturn 0;\n"
        "\t}\n"
        "\tif (bar & 1) {\n"
        "\t\tre_mmio = NULL;\n"
        "\t\trep->re_base_port = bar & ~3U;\n"
        "\t\tprintf(\"%%s: registos em I/O 0x%%lx\\n\", rep->re_name,\n"
        "\t\t\t(unsigned long) rep->re_base_port);\n"
        "\t}\n"
        "\telse {\n"
        "\t\tu32_t membase;\n"
        "\t\tu8_t *m;\n"
        "\n"
        "\t\tmembase = bar & ~0xfU;\n"
        "\t\tm = vm_map_phys(SELF, (void *) (membase & ~0xfffU), 0x1000);\n"
        "\t\tif (m == NULL || m == (u8_t *) MAP_FAILED) {\n"
        "\t\t\tprintf(\"%%s: vm_map_phys(0x%%08lx) falhou\\n\",\n"
        "\t\t\t\trep->re_name, (unsigned long) membase);\n"
        "\t\t\tre_mmio = NULL;\n"
        "\t\t\treturn 0;\n"
        "\t\t}\n"
        "\t\tre_mmio = m + (membase & 0xfffU);\n"
        "\t\trep->re_base_port = 0;\n"
        "\t\tprintf(\"%%s: registos em MMIO 0x%%08lx\\n\", rep->re_name,\n"
        "\t\t\t(unsigned long) membase);\n"
        "\t}\n"
        "\n"
        "\tilr = pci_attr_r8(devind, PCI_ILR);\n"
        "\trep->re_irq = ilr;\n"
        % MARK
    )
    text = sub1(text, old_bar, new_bar, "rl_probe/BAR")

    text = sub1(text, old_out, new_out, "rl_out*")


    # ---- 6. rl_init: ver o DL_CONF (recebido, ENXIO, concluido) ----------
    text = sub1(
        text,
        "\tre_t *rep;\n\tmessage reply_mess;\n\n\tif (first_time) {\n",
        "\tre_t *rep;\n\tmessage reply_mess;\n\n"
        "\tprintf(\"rtl8169: DL_CONF recebido\\n\");\t/* " + MARK + " */\n"
        "\tif (first_time) {\n",
        "rl_init/DL_CONF",
    )
    text = sub1(
        text,
        "\t\tif (rep->re_mode == REM_DISABLED) {\n"
        "\t\t\t/* Probe failed, or the device is configured off. */\n"
        "\t\t\treply_mess.m_type = DL_CONF_REPLY;\n",
        "\t\tif (rep->re_mode == REM_DISABLED) {\n"
        "\t\t\t/* Probe failed, or the device is configured off. */\n"
        "\t\t\tprintf(\"%s: sem placa (re_seen=%d) -> DL_CONF ENXIO\\n\",\n"
        "\t\t\t\trep->re_name, rep->re_seen);\t/* " + MARK + " */\n"
        "\t\t\treply_mess.m_type = DL_CONF_REPLY;\n",
        "rl_init/ENXIO",
    )
    text = sub1(
        text,
        "\t\tif (rep->re_mode == REM_ENABLED)\n"
        "\t\t\trl_init_hw(rep);\n"
        "\t}\n",
        "\t\tif (rep->re_mode == REM_ENABLED)\n"
        "\t\t\trl_init_hw(rep);\n"
        "\t\tprintf(\"%s: init_hw concluido (mode=%d)\\n\", rep->re_name,\n"
        "\t\t\trep->re_mode);\t/* " + MARK + " */\n"
        "\t}\n",
        "rl_init/concluido",
    )

    # ---- 7. rl_init_hw: MAC sempre no log --------------------------------
    text = sub1(
        text,
        "\trl_confaddr(rep);\n#if VERBOSE\n"
        "\tprintf(\"%s: Ethernet address \", rep->re_name);\n",
        "\trl_confaddr(rep);\n"
        "\t{\n"
        "\t\tint j;\t/* " + MARK + ": MAC sempre no log (o init correu) */\n"
        "\n"
        "\t\tprintf(\"%s: MAC \", rep->re_name);\n"
        "\t\tfor (j = 0; j < 6; j++)\n"
        "\t\t\tprintf(\"%02x%c\",\n"
        "\t\t\t\t(unsigned) rep->re_address.ea_addr[j],\n"
        "\t\t\t\tj < 5 ? ':' : '\\n');\n"
        "\t}\n"
        "#if VERBOSE\n"
        "\tprintf(\"%s: Ethernet address \", rep->re_name);\n",
        "rl_init_hw/MAC",
    )

    # ---- 8. rl_reset_hw: reset falhado com newline + modelo/TCR ----------
    text = sub1(
        text,
        "\tSPIN_UNTIL(!(rl_inb(port, RL_CR) & RL_CR_RST), 1000000);\n"
        "\tif (rl_inb(port, RL_CR) & RL_CR_RST)\n"
        "\t\tprintf(\"rtl8169: reset failed to complete\");\n",
        "\tSPIN_UNTIL(!(rl_inb(port, RL_CR) & RL_CR_RST), 1000000);\n"
        "\tif (rl_inb(port, RL_CR) & RL_CR_RST)\n"
        "\t\tprintf(\"rtl8169: reset failed to complete (CR=0x%x)\\n\",\n"
        "\t\t\trl_inb(port, RL_CR));\t/* " + MARK + ": faltava o \\n */\n",
        "rl_reset_hw/reset",
    )
    text = sub1(
        text,
        "\tmdio_write(port, MII_CTRL, MII_CTRL_RST);\n"
        "\tfor (i = 0; i < 1000; i++) {\n",
        "\tprintf(\"%s: TCR=0x%08lx modelo=%s\\n\", rep->re_name,\n"
        "\t\t(unsigned long) t, rep->re_model);\t/* " + MARK + " */\n"
        "\tmdio_write(port, MII_CTRL, MII_CTRL_RST);\n"
        "\tfor (i = 0; i < 1000; i++) {\n",
        "rl_reset_hw/modelo",
    )

    # ---- 9. SIGTERM: sem exit() (sys_exit negado -> for(;;) em sef_exit) -
    text = sub1(
        text,
        "\trep = &re_state;\n"
        "\tif (rep->re_mode == REM_ENABLED)\n"
        "\t\trl_outb(rep->re_base_port, RL_CR, RL_CR_RST);\n"
        "\n"
        "\texit(0);\n"
        "}\n",
        "\trep = &re_state;\n"
        "\tif (rep->re_mode == REM_ENABLED)\n"
        "\t\trl_outb(rep->re_base_port, RL_CR, RL_CR_RST);\n"
        "\n"
        "\t/*\n"
        "\t * " + MARK + ": NAO chamar exit() aqui.  Este driver e' um servico\n"
        "\t * SEF e o exit() cai em sef_exit() -> sys_exit() -> o kernel NEGA\n"
        "\t * (ECALLDENIED: /etc/system.conf.d/rtl8169 nao tem EXIT no `system`\n"
        "\t * e o /bin/service nao conhece esse nome) -> sef_exit imprime\n"
        "\t * \"Warning: system service N couldn't exit\" e fica em `for(;;) {}`\n"
        "\t * a queimar CPU na prioridade do driver (\"SYSTEM: denied request\n"
        "\t * 53\" = SYS_EXIT = KERNEL_CALL+53).  O handler so' reinicia a placa\n"
        "\t * e volta: o SEF retoma o receive e o RS mata com SIGKILL.\n"
        "\t */\n"
        "}\n",
        "SIGTERM",
    )

    SRC.write_text(text)
    print("rtl8169.c patched OK (%d bytes)" % len(text))
    return 0


if __name__ == "__main__":
    sys.exit(main())
