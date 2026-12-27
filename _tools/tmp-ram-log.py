#!/usr/bin/env python3
"""Extrai do despejo de RAM um troco de texto a volta de um marcador.

O `/var/run/girotron-hdc.log` e' escrito pelo `rc` (saida dos servicos) e vive
na RAM; aqui procura-se um marcador e imprime-se o texto que o rodeia, por
ordem, para se ver a cronologia tal como ficou no ficheiro.

Uso: python3 tmp-ram-log.py /tmp/ramHd.bin "service up /service/ahci exit=" [antes] [depois]
"""

import sys

PRINTABLE = set(range(32, 127)) | {9, 10, 13}


def main(argv):
    dump = argv[0] if argv else "/tmp/ramHd.bin"
    marker = (argv[1] if len(argv) > 1 else "service up /service/ahci exit=")
    before = int(argv[2]) if len(argv) > 2 else 800
    after = int(argv[3]) if len(argv) > 3 else 1600
    with open(dump, "rb") as handle:
        data = handle.read()
    raw = marker.encode()
    start = 0
    seen = 0
    while True:
        index = data.find(raw, start)
        if index < 0:
            break
        seen += 1
        chunk = data[max(0, index - before):index + len(raw) + after]
        text = "".join(chr(byte) if byte in PRINTABLE else "\n"
            for byte in chunk)
        print("===== ocorrencia %d em 0x%x" % (seen, index))
        print(text)
        start = index + len(raw)
    if seen == 0:
        print("marcador nao encontrado")


if __name__ == "__main__":
    main(sys.argv[1:])