#!/usr/bin/env python3
"""Alarga a ACL `pci class` do servico `ahci` no /etc/system.conf do MINIX.

Porque: o driver so ve os dispositivos PCI que a sua ACL deixa ver, e o
`pci_first_dev()` do servico `pci` filtra por classe. A entrada original era

    pci class
            1/6/1           # Mass storage / SATA / AHCI
    ;

o que cobre os controladores AHCI de classe 01:06:01 (Intel e AMD FCH em modo
AHCI) mas deixa o driver **cego** quando o BIOS poe o FCH em modo IDE (01:01)
ou RAID (01:04): nesse caso o `ahci` nao ve nada, faz `panic` e o `rc` so
mostra "indisponivel". Com esta ACL o driver ve tambem esses controladores e
escreve no registo de arranque qual e a classe e porque os recusa (nunca os
reserva). Isto e o que permite diagnosticar o HP EliteDesk 705 G1 sem adivinhar
(`USB-ERROS-E-RESOLUCOES.md` §36 e §37).

Uso:
    python3 Patch-GiroTron-AhciAcl.py ENTRADA.conf SAIDA.conf
"""

import sys
from pathlib import Path

OLD = "\tpci class\n\t\t1/6/1\t\t# Mass storage / SATA / AHCI\n\t;\n"

NEW = (
    "\tpci class\n"
    "\t\t1/6/1\t\t# Mass storage / SATA / AHCI (Intel ICH e AMD FCH)\n"
    "\t\t1/6\t\t# SATA com outro programa de interface (reportado)\n"
    "\t\t1/1\t\t# IDE: FCH em modo IDE (so diagnostico, nao reserva)\n"
    "\t\t1/4\t\t# RAID: FCH em modo RAID (so diagnostico, nao reserva)\n"
    "\t;\n"
)


def main(argv):
    if len(argv) != 3:
        raise SystemExit("uso: Patch-GiroTron-AhciAcl.py ENTRADA SAIDA")
    source, target = Path(argv[1]), Path(argv[2])
    text = source.read_text()

    if NEW in text:
        print("ACL ja alargada; nada a fazer")
        target.write_text(text)
        return 0

    count = text.count(OLD)
    if count != 1:
        raise SystemExit("bloco `pci class` do ahci: {} ocorrencias "
                         "(esperava 1)".format(count))
    text = text.replace(OLD, NEW)
    target.write_text(text)
    print("ACL do ahci alargada: 1/6/1 + 1/6 + 1/1 + 1/4 ({} -> {} bytes)"
          .format(source.stat().st_size, target.stat().st_size))
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))