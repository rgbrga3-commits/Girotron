#!/usr/bin/env python3
"""Deriva o script de arranque QEMU de teste, acrescentando o controlador HDA.

Le o script de arranque existente (o mesmo usado nos testes de interface) e
insere `-device intel-hda -device hda-duplex` logo depois de `-machine q35`,
para o MINIX encontrar um controlador Intel HDA no barramento PCI (o HP
EliteDesk 705 G1 tem o equivalente AMD FCH Azalia, com o mesmo protocolo).

Uso:
    python3 Make-HdaBootScript.py <script-origem> [script-saida]
"""

import sys

ANCHOR = "-machine q35 \\\n"
EXTRA = ANCHOR + "\t-device intel-hda \\\n\t-device hda-duplex \\\n"


def main(argv):
    source = argv[1] if len(argv) > 1 else "/tmp/bt15.sh"
    target = argv[2] if len(argv) > 2 else "/tmp/bt-hda.sh"

    with open(source, "r", encoding="utf-8", errors="surrogateescape") as handle:
        text = handle.read()

    if ANCHOR not in text:
        raise SystemExit("ancora '-machine q35' nao encontrada em " + source)

    text = text.replace(ANCHOR, EXTRA, 1)

    with open(target, "w", encoding="utf-8", errors="surrogateescape") as handle:
        handle.write(text)

    print("escrito:", target)


if __name__ == "__main__":
    main(sys.argv)