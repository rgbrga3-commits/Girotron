#!/usr/bin/env python3
"""Escreve uma linha no guest em BLOCOS, com pausa entre eles.

Uso: python3 tmp-qmp-slowline.py <porta> <shot.ppm> <linha> [bloco] [pausa]

O teclado USB emulado (usb-kbd + kbdmux do MINIX) perde eventos quando se
enviam muitas teclas seguidas: o buffer enche e o resto e' descartado. Aqui
envia-se `bloco` teclas (por omissao 8), espera-se `pausa` segundos (15) para
o guest consumir, e so' depois o bloco seguinte.
"""
import importlib.util
import sys
import time
from pathlib import Path

HERE = Path(__file__).resolve().parent
spec = importlib.util.spec_from_file_location("qtype", str(HERE / "tmp-qmp-type.py"))
qtype = importlib.util.module_from_spec(spec)
spec.loader.exec_module(qtype)


def send_keys(command, names, delay):
    for name in names:
        qtype.send_key(command, name, True)
        qtype.send_key(command, name, False)
        time.sleep(delay)


def warmup(command):
    """O kbdmux do MINIX perde a PRIMEIRA tecla depois de uma pausa longa
    (visto no S43: 'var/run' chegou 'ar/run'). Um shift sem uso acorda o
    teclado sem escrever nada."""
    qtype.send_key(command, "shift", True)
    time.sleep(0.15)
    qtype.send_key(command, "shift", False)
    time.sleep(1.0)


def main():
    port = int(sys.argv[1])
    shot = sys.argv[2]
    line = sys.argv[3]
    block = int(sys.argv[4]) if len(sys.argv) > 4 else 8
    pause = float(sys.argv[5]) if len(sys.argv) > 5 else 15.0
    prefix = sys.argv[6] if len(sys.argv) > 6 else ""

    sock, command = qtype.connect(port)
    print("ligado ao QMP", port, flush=True)

    if prefix:
        names = [prefix] * block
        while names:
            warmup(command)
            send_keys(command, names, 0.5)
            names = names[block:]
            if names:
                print("backspace + pausa", flush=True)
                time.sleep(pause)

    pending = list(line) + ["\n"]
    index = 0
    while index < len(pending):
        chunk = pending[index:index + block]
        names = []
        for ch in chunk:
            mapped = qtype.CHARMAP.get(ch)
            if mapped is None:
                print("sem mapa para", repr(ch), flush=True)
                continue
            names.extend(mapped)
        print("bloco", index, repr("".join(chunk)), flush=True)
        warmup(command)
        send_keys(command, names, 0.6)
        index += block
        if index < len(pending):
            time.sleep(pause)
    print("a esperar o comando acabar ...", flush=True)
    time.sleep(20)
    print("screendump:", command(
        {"execute": "screendump", "arguments": {"filename": shot}}), flush=True)
    sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())