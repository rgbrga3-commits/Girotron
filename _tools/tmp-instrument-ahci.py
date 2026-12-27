#!/usr/bin/env python3
# Instrumentacao diagnostica do ahci.c (so marcas de rasto; AVX/PAE intocados)
import pathlib
p = pathlib.Path('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/drivers/storage/ahci/ahci.c')
s = p.read_text(encoding='utf-8', errors='replace')
orig = s

old1 = "port_write(ps, AHCI_PORT_CI, 1 << cmd);"
new1 = ('ahci_trace("issue CI", (unsigned long) (((unsigned long) (ps - port_state) << 8) |\n'
        '	    (unsigned long) cmd), 1);\n\t' + old1)
n1 = s.count(old1)
s = s.replace(old1, new1, 1)
print('issue CI:', n1)

old2 = "static void port_wait(struct port_state *ps)\n{\n"
new2 = (old2 + '\tahci_trace("wait entra", (unsigned long) (((unsigned long) ps->state << 8) |\n'
        '	    (unsigned long) (ps - port_state)), 1);\n')
n2 = s.count(old2)
s = s.replace(old2, new2, 1)
print('wait entra:', n2)

if n1 < 1 or n2 < 1:
    raise SystemExit('ancoras nao encontradas; nada gravado')
if s == orig:
    raise SystemExit('sem alteracoes')
p.write_text(s, encoding='utf-8')
print('gravado:', p)
