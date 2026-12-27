#!/usr/bin/env python3
"""Escreve uma linha no teclado do guest (QMP) com pausa por tecla.

Uso: python3 tmp-qmp-line.py <porta> <shot.ppm> <linha> [atraso]

O console do GiroTron perde caracteres quando se escreve a 40 ms por tecla
(o tmp-qmp-type.py); aqui o atraso por omissao e' 250 ms.
"""
import importlib.util
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("qtype", str(HERE / "tmp-qmp-type.py"))
qtype = importlib.util.module_from_spec(spec)
spec.loader.exec_module(qtype)


def main():
    port = int(sys.argv[1])
    shot = sys.argv[2]
    line = sys.argv[3]
    delay = float(sys.argv[4]) if len(sys.argv) > 4 else 0.25
    sock, command = qtype.connect(port)
    time.sleep(1.0)
    print("escreve:", repr(line), flush=True)
    qtype.type_text(command, line, delay=delay)
    qtype.type_text(command, "\n", delay=delay)
    time.sleep(6)
    print("screendump:", command(
        {"execute": "screendump", "arguments": {"filename": shot}}), flush=True)
    sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())