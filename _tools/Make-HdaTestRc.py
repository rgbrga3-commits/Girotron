#!/usr/bin/env python3
"""Gera um rc.local de diagnostico que arranca o driver hdaudio.

Nao toca no rc.local de produto: le-o, insere um bloco antes do arranque da
interface e escreve o resultado noutro ficheiro (por omissao
/tmp/rc-hda.local). A imagem de teste e construida com este ficheiro.

Uso:
    python3 Make-HdaTestRc.py <rc.local> [saida]
"""

import sys

MARKER = '        boot_status "GiroTron: starting USB host controller"'

BLOCK = """        # DIAGNOSTICO do audio (imagem temporaria).
        boot_status "DIAG ls /service/hdaudio: $(/bin/ls -l /service/hdaudio 2>&1)"
        boot_status "DIAG ls /etc/system.conf.d/hdaudio: $(/bin/ls -l /etc/system.conf.d/hdaudio 2>&1)"
        boot_status "DIAG head conf: $(/usr/bin/head -c 40 /etc/system.conf.d/hdaudio 2>&1 | /usr/bin/tr '\\n' ' ')"
        boot_status "DIAG ls /tmp/audiotest: $(/bin/ls -l /tmp/audiotest 2>&1)"
        boot_status "DIAG cat /tmp/audiotest: $(/bin/cat /tmp/audiotest 2>&1)"
        boot_status "DIAG -x /service/hdaudio: $( [ -x /service/hdaudio ] && echo sim || echo nao )"
"""


def main(argv):
    source = argv[1] if len(argv) > 1 else "girotron-15b-rc.local"
    target = argv[2] if len(argv) > 2 else "/tmp/rc-hda.local"
    path = argv[3] if len(argv) > 3 else "/service/hdaudio"

    with open(source, "r", encoding="utf-8", errors="surrogateescape") as handle:
        text = handle.read()

    if MARKER not in text:
        raise SystemExit("marcador nao encontrado: " + MARKER)

    text = text.replace(MARKER, BLOCK.format(path=path) + MARKER, 1)

    with open(target, "w", encoding="utf-8", errors="surrogateescape") as handle:
        handle.write(text)

    print("escrito:", target, "(arranca", path + ")")


if __name__ == "__main__":
    main(sys.argv)