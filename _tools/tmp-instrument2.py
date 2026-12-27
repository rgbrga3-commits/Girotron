#!/usr/bin/env python3
import pathlib
p = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c')
s = p.read_text(encoding='utf-8', errors='replace')
orig = s

old = ("static void port_hardreset(struct port_state *ps)\n{\n"
       "\t/* Perform a port-level (hard) reset on the given port.\n\t */\n\n"
       "\tport_write(ps, AHCI_PORT_SCTL, AHCI_PORT_SCTL_DET_INIT);\n\n"
       "\tmicro_delay(COMRESET_DELAY * 1000);\t/* COMRESET_DELAY is in ms */\n\n"
       "\tport_write(ps, AHCI_PORT_SCTL, AHCI_PORT_SCTL_DET_NONE);\n}")
new = ("static void port_hardreset(struct port_state *ps)\n{\n"
       "\t/* Perform a port-level (hard) reset on the given port.\n\t */\n\n"
       "\tahci_trace(\"hardreset det init\", (unsigned long) (ps - port_state), 1);\n"
       "\tport_write(ps, AHCI_PORT_SCTL, AHCI_PORT_SCTL_DET_INIT);\n"
       "\tahci_trace(\"hardreset apos init\", (unsigned long) (ps - port_state), 1);\n\n"
       "\tmicro_delay(COMRESET_DELAY * 1000);\t/* COMRESET_DELAY is in ms */\n"
       "\tahci_trace(\"hardreset apos delay\", (unsigned long) (ps - port_state), 1);\n\n"
       "\tport_write(ps, AHCI_PORT_SCTL, AHCI_PORT_SCTL_DET_NONE);\n"
       "\tahci_trace(\"hardreset det none\", (unsigned long) (ps - port_state), 1);\n}")
n = s.count(old)
print('hardreset ancora:', n)
if n < 1:
    raise SystemExit('ancora nao encontrada')
s = s.replace(old, new, 1)

# Marca depois do set_timer em port_init (fim da inicializacao da porta)
old2 = "\tset_timer(&ps->cmd_info[0].timer, ahci_spinup_timeout,\n\t\tport_timeout, BUILD_ARG(ps - port_state, 0));\n}"
new2 = ("\tset_timer(&ps->cmd_info[0].timer, ahci_spinup_timeout,\n\t\tport_timeout, BUILD_ARG(ps - port_state, 0));\n"
        "\tahci_trace(\"porta init ok\", (unsigned long) (ps - port_state), 1);\n}")
n2 = s.count(old2)
print('porta init ok ancora:', n2)
if n2 < 1:
    raise SystemExit('ancora2 nao encontrada')
s = s.replace(old2, new2, 1)

if s == orig:
    raise SystemExit('sem alteracoes')
p.write_text(s, encoding='utf-8')
print('gravado')
