#!/usr/bin/env python3
"""Injecta teclas por QMP input-send-event e tira uma captura por passo.

Uso: python _tools/tmp-qmp-keys.py <porta> <prefixo> tab,right,right

Diferente do HMP sendkey (que precisa de um teclado "corrente" no monitor),
input-send-event vai para o handler de entrada ativo do QEMU. Cada passo grava
<prefixo>-<n>.ppm com o ecra logo depois da tecla.
"""
import json
import os
import socket
import sys
import time

STEP_SLEEP = float(os.environ.get("STEP_SLEEP", "1.2"))


def connect(port):
    sock = socket.create_connection(("127.0.0.1", port), timeout=20)
    stream = sock.makefile("rwb", buffering=0)

    def command(payload):
        stream.write((json.dumps(payload) + "\n").encode("ascii"))
        while True:
            line = stream.readline()
            if not line:
                raise SystemExit("QMP fechou a ligacao")
            answer = json.loads(line.decode("utf-8", "replace"))
            if "event" in answer:
                continue
            return answer

    command({"execute": "qmp_capabilities"})
    return sock, command


def key(command, name, down):
    return command({
        "execute": "input-send-event",
        "arguments": {"events": [
            {"type": "key", "data": {"down": down,
                                     "key": {"type": "qcode", "data": name}}}
        ]},
    })


def send_step(command, step):
    """Uma tecla ou um combo ('ctrl+alt+u'): desce por ordem, sobe ao contrario."""
    names = [part for part in step.split("+") if part]
    answer = {"return": {}}
    for name in names:
        answer = key(command, name, True)
        if "error" in answer:
            return answer
    for name in reversed(names):
        answer = key(command, name, False)
        if "error" in answer:
            return answer
    return answer


def main():
    port = int(sys.argv[1])
    prefix = sys.argv[2]
    steps = sys.argv[3].split(",") if len(sys.argv) > 3 else ["tab"]

    sock, command = connect(port)
    print("ligado ao QMP", port, flush=True)
    for index, step in enumerate(steps, 1):
        if step.startswith("sleep:"):
            time.sleep(float(step.split(":", 1)[1]))
            continue
        print("tecla", step, send_step(command, step), flush=True)
        time.sleep(STEP_SLEEP)
        shot = "{}-{}.ppm".format(prefix, index)
        print("captura", command({"execute": "screendump",
                                  "arguments": {"filename": shot}}), flush=True)
    sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())