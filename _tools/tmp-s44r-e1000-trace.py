#!/usr/bin/env python3
"""S44R: marcas 0xE9 no e1000 por substituicao de texto exato.

Porque: o rasto S44P nao escreveu um unico byte. Causa apurada: sem linhas
`io` no system.conf o RS poe CHECK_IO_PORT com ZERO faixas e o kernel recusa
todo o sys_devio (EPERM). Com `io e9:1` na config (tmp-s44-e1000-io.conf) o
canal volta a funcionar.  Estas marcas respondem a duas perguntas:
  E1K BOOT / E1K LOOP  -> o driver arranca e entra no laco?
  E1K dl_conf / pci_init / probe / init_hw -> onde o DL_CONF para?

Uso:  python3 tmp-s44r-e1000-trace.py [--restore]
"""
import os
import shutil
import sys
from pathlib import Path

SRC = Path(os.environ.get(
    "E1000_SRC", "/root/minix-src/minix/drivers/net/e1000/e1000.c"))
CLEAN = SRC.with_name("e1000.c.s44r-clean")
MARK = "E44R_TRACE"

HELPER = r'''
/* E44R_TRACE: rasto na porta 0xE9 (isa-debugcon do QEMU). */
#include <minix/syslib.h>
#include <minix/vm.h>
#include <minix/com.h>
static void e1k_tr(const char *s)
{
    while (*s)
        (void) sys_outb(0xe9, (u32_t)(unsigned char)*s++);
}
static void e1k_trn(const char *s, int v)
{
    char b[128], d[12];
    int i = 0, j = 0;
    unsigned int u;

    while (*s && i < 100)
        b[i++] = *s++;
    if (v < 0) {
        b[i++] = '-';
        u = (unsigned int)(-v);
    } else
        u = (unsigned int)v;
    if (u == 0)
        d[j++] = '0';
    while (u > 0) { d[j++] = (char)('0' + (u % 10)); u /= 10; }
    while (j > 0 && i < 120)
        b[i++] = d[--j];
    b[i++] = '\n';
    b[i] = '\0';
    e1k_tr(b);
}
'''

# (texto exato a procurar, texto que fica) -- cada um tem de aparecer 1 vez
EDITS = [
    ('#include "e1000_pci.h"\n',
     '#include "e1000_pci.h"\n' + HELPER),

    ('    v = 0;\n    (void) env_parse("instance", "d", 0, &v, 0, 255);\n',
     '    e1k_tr("E1K BOOT\\n");\n'
     # S44Z: o driver morre entre BOOT e announce (tsc_calibrate).  Estas
     # marcas dizem exatamente o que o kernel responde ao sys_getinfo.
     '    { static char ci[256]; int gr, gz, hz = -1;\n'
     '      memset(ci, 0, sizeof(ci));\n'
     '      gr = sys_getinfo(GET_CPUINFO, ci, sizeof(ci), 0, 0);\n'
     '      e1k_trn("E1K getcpuinfo r=", gr);\n'
     '      gz = sys_getinfo(GET_HZ, &hz, sizeof(hz), 0, 0);\n'
     '      e1k_trn("E1K gethz r=", gz);\n'
     '      e1k_trn("E1K hz=", hz);\n'
     '      e1k_trn("E1K freq=", *(int *)(ci + 12));\n'
     '    }\n'
     '    v = 0;\n    (void) env_parse("instance", "d", 0, &v, 0, 255);\n'),

    ('    /* Announce we are up! */\n    netdriver_announce();\n',
     '    e1k_tr("E1K announce\\n");\n'
     '    /* Announce we are up! */\n    netdriver_announce();\n'
     '    e1k_tr("E1K announce ok\\n");\n'),

    ('    /*\n     * Enter the main driver loop.\n     */\n    while (TRUE)\n',
     '    e1k_tr("E1K LOOP\\n");\n'
     '    /*\n     * Enter the main driver loop.\n     */\n    while (TRUE)\n'),

    ('\tswitch (m.m_type)\n\t{\n\t    case DL_WRITEV_S:',
     '\te1k_trn("E1K msg ", m.m_type);\n'
     '\tswitch (m.m_type)\n\t{\n\t    case DL_WRITEV_S:'),

    ('    E1000_DEBUG(3, ("e1000: init()\\n"));\n',
     '    e1k_tr("E1K dl_conf\\n");\n'
     '    E1000_DEBUG(3, ("e1000: init()\\n"));\n'),

    ('    /* Initialize the PCI bus. */\n    pci_init();\n',
     '    e1k_tr("E1K pci_init\\n");\n'
     '    /* Initialize the PCI bus. */\n    pci_init();\n'
     '    e1k_tr("E1K pci_init ok\\n");\n'),

    ('    if ((r = pci_first_dev(&devind, &vid, &did)) == 0)\n    {\n\treturn FALSE;\n    }\n',
     '    e1k_tr("E1K first_dev\\n");\n'
     '    if ((r = pci_first_dev(&devind, &vid, &did)) == 0)\n    {\n'
     '\te1k_tr("E1K sem device\\n");\n'
     '\treturn FALSE;\n    }\n'
     '    e1k_trn("E1K devind ", devind);\n'),

    ('        reply_mess.m_type  = DL_CONF_REPLY;\n'
     '        reply_mess.m_netdrv_net_dl_conf.stat = ENXIO;\n',
     '        e1k_tr("E1K DL_CONF ENXIO\\n");\n'
     '        reply_mess.m_type  = DL_CONF_REPLY;\n'
     '        reply_mess.m_netdrv_net_dl_conf.stat = ENXIO;\n'),

    ('    memcpy(reply_mess.m_netdrv_net_dl_conf.hw_addr, e->address.ea_addr,\n'
     '\t    sizeof(reply_mess.m_netdrv_net_dl_conf.hw_addr));\n'
     '    mess_reply(mp, &reply_mess);\n',
     '    e1k_tr("E1K DL_CONF ok\\n");\n'
     '    memcpy(reply_mess.m_netdrv_net_dl_conf.hw_addr, e->address.ea_addr,\n'
     '\t    sizeof(reply_mess.m_netdrv_net_dl_conf.hw_addr));\n'
     '    mess_reply(mp, &reply_mess);\n'),

    ('static int e1000_init_hw(e)\ne1000_t *e;\n{\n',
     'static int e1000_init_hw(e)\ne1000_t *e;\n{\n'
     '    e1k_tr("E1K init_hw\\n");\n'),

    # S44S: o S44R parou em "E1K devind 2" e o driver reiniciou (panic ou
    # reinicio do SEF). Estas marcas dizem qual dos passos seguintes rebenta.
    ('    /* Inform the user about the new card. */\n'
     '    if (!(dname = pci_dev_name(vid, did)))\n'
     '    {\n'
     '        dname = "Intel Pro/1000 Gigabit Ethernet Card";\n'
     '    }\n',
     '    e1k_tr("E1K devname\\n");\n'
     '    /* Inform the user about the new card. */\n'
     '    if (!(dname = pci_dev_name(vid, did)))\n'
     '    {\n'
     '        dname = "Intel Pro/1000 Gigabit Ethernet Card";\n'
     '    }\n'),

    ('    /* Reserve PCI resources found. */\n'
     '    if ((r = pci_reserve_ok(devind)) != OK)\n'
     '    {\n'
     '        panic("failed to reserve PCI device: %d", r);\n'
     '    }\n',
     '    e1k_tr("E1K reserve\\n");\n'
     '    /* Reserve PCI resources found. */\n'
     '    if ((r = pci_reserve_ok(devind)) != OK)\n'
     '    {\n'
     '        e1k_trn("E1K reserve FAIL r=", r);\n'
     '        panic("failed to reserve PCI device: %d", r);\n'
     '    }\n'
     '    e1k_tr("E1K reserve ok\\n");\n'),

    ('    /* Read PCI configuration. */\n'
     '    e->irq   = pci_attr_r8(devind, PCI_ILR);\n',
     '    e1k_tr("E1K irq/bar\\n");\n'
     '    /* Read PCI configuration. */\n'
     '    e->irq   = pci_attr_r8(devind, PCI_ILR);\n'),

    ('    if (ioflag) panic("PCI BAR is not for memory");\n\n'
     '    e->regs  = vm_map_phys(SELF, (void *) base, size);\n'
     '    if (e->regs == (u8_t *) -1) {\n'
     '\t\tpanic("failed to map hardware registers from PCI");\n'
     '    }\n',
     '    e1k_trn("E1K bar base=", (int) base);\n'
     '    e1k_trn("E1K bar size=", (int) size);\n'
     '    e1k_trn("E1K bar ioflag=", ioflag);\n'
     '    if (ioflag) panic("PCI BAR is not for memory");\n\n'
     '    e1k_tr("E1K vm_map\\n");\n'
     '    { message vmm; int vmr;\n'
     '      memset(&vmm, 0, sizeof(vmm));\n'
     '      vmm.m_lsys_vm_map_phys.ep = SELF;\n'
     '      vmm.m_lsys_vm_map_phys.phaddr = base;\n'
     '      vmm.m_lsys_vm_map_phys.len = size;\n'
     '      vmr = _taskcall(VM_PROC_NR, VM_MAP_PHYS, &vmm);\n'
     '      e1k_trn("E1K vm_map r=", vmr);\n'
     '      e->regs = (u8_t *) vmm.m_lsys_vm_map_phys.reply; }\n'
     '    if (e->regs == (u8_t *) -1) {\n'
     '\t\te1k_tr("E1K vm_map FAIL\\n");\n'
     '\t\tpanic("failed to map hardware registers from PCI");\n'
     '    }\n'
     '    e1k_tr("E1K vm_map ok\\n");\n'),

    ('    status[0] = e1000_reg_read(e, E1000_REG_STATUS);',
     '    e1k_tr("E1K reg_read\\n");\n'
     '    status[0] = e1000_reg_read(e, E1000_REG_STATUS);'),
]


def main():
    if "--restore" in sys.argv[1:]:
        if not CLEAN.exists():
            print("sem copia limpa:", CLEAN)
            return 1
        SRC.write_text(CLEAN.read_text())
        CLEAN.unlink()
        print("e1000.c restaurado")
        return 0
    text = SRC.read_text()
    if MARK in text:
        print("e1000.c ja' instrumentado")
        return 0
    if not CLEAN.exists():
        shutil.copyfile(SRC, CLEAN)
    for old, new in EDITS:
        n = text.count(old)
        if n != 1:
            print("FALHA: %d ocorrencias de %r" % (n, old[:60]))
            return 1
        text = text.replace(old, new, 1)
    if MARK not in text:
        text = text.replace("/* E44R_TRACE", "/* %s E44R_TRACE" % MARK)
    SRC.write_text(text)
    print("e1000.c instrumentado (%d marcas)" % len(EDITS))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
