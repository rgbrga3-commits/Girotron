#!/usr/bin/env python3
# So imagem de diagnostico: acrescenta DEVIO + io 402 a stanza ahci
# para o rasto por sys_outb/debugcon funcionar.
import pathlib, sys
src = pathlib.Path('/tmp/diag-system.conf')
out = pathlib.Path('/tmp/diag-system-new.conf')
s = src.read_text(encoding='utf-8', errors='replace')

old_sys = "\tsystem\n\t\tUMAP\t\t# 14\n\t\tVUMAP\t\t# 18\n\t\tIRQCTL\t\t# 19\n\t;"
# A stanza ahci e a primeira ocorrencia; substituir so ai.
i = s.find('service ahci')
if i < 0:
    raise SystemExit('stanza ahci nao encontrada')
j = s.find(old_sys, i)
if j < 0:
    raise SystemExit('bloco system nao encontrado na stanza ahci')
new_sys = ("\tsystem\n\t\tUMAP\t\t# 14\n\t\tVUMAP\t\t# 18\n\t\tIRQCTL\t\t# 19\n"
           "\t\tDEVIO\t\t# 21 (diag debugcon)\n\t;\n"
           "\tio\t402\t\t# debugcon QEMU (diag ahci)\n\t;")
s = s[:j] + new_sys + s[j+len(old_sys):]
out.write_text(s, encoding='utf-8')
print('gravado', out)
# mostrar o resultado
k = s.find('service ahci')
print(s[k:k+420])
