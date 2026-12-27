#!/usr/bin/env python3
"""Move o ponteiro (PS/2, eventos relativos) e clica, pela ligacao QMP.

Uso: python tmp-qmp-mouse.py <porta> <dx> <dy> <cliques> [prefixo-captura]

O rato do GiroTron e relativo: enviam-se passos pequenos para o desktop
acompanhar, e no fim um clique esquerdo. Cada passo e um evento `rel`.
"""

import json
import socket
import sys
import time

STEP = 8          # pixels por evento (o desktop processa um por leitura)
PAUSE = 0.03


def connect(port):
    sock = socket.create_connection(("127.0.0.1", port), 5)
    stream = sock.makefile("rwb", buffering=0)

    def readline():
        line = stream.readline()
        if not line:
            raise ConnectionError("QMP fechou")
        return json.loads(line.decode("utf-8", "replace"))

    readline()
    stream.write(json.dumps({"execute": "qmp_capabilities"}).encode() + b"\n")
    readline()

    def command(payload):
        stream.write(json.dumps(payload).encode() + b"\n")
        while True:
            answer = readline()
            if "return" in answer or "error" in answer:
                return answer

    return sock, command


def move(command, axis, amount):
    while amount != 0:
        step = STEP if amount > 0 else -STEP
        if abs(amount) < STEP:
            step = amount
        amount -= step
        command({
            "execute": "input-send-event",
            "arguments": {"events": [
                {"type": "rel", "data": {"axis": axis, "value": step}}
            ]},
        })
        time.sleep(PAUSE)


def click(command, button):
    command({"execute": "input-send-event", "arguments": {"events": [
        {"type": "btn", "data": {"down": True, "button": button}}]}})
    time.sleep(0.05)
    command({"execute": "input-send-event", "arguments": {"events": [
        {"type": "btn", "data": {"down": False, "button": button}}]}})
    time.sleep(0.05)


def main():
    port = int(sys.argv[1])
    dx = int(sys.argv[2])
    dy = int(sys.argv[3])
    clicks = int(sys.argv[4]) if len(sys.argv) > 4 else 1
    shot = sys.argv[5] if len(sys.argv) > 5 else None

    sock, command = connect(port)
    print("ligado ao QMP", port, "delta", dx, dy, "cliques", clicks, flush=True)
    move(command, "x", dx)
    move(command, "y", dy)
    time.sleep(0.2)
    for _ in range(clicks):
        click(command, "left")
        time.sleep(0.3)
    if shot:
        time.sleep(0.6)
        print("captura", command({"execute": "screendump",
                                  "arguments": {"filename": shot}}), flush=True)
    sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())