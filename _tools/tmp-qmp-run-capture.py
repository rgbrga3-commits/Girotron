#!/usr/bin/env python3
"""Envia teclas e captura o ecra em ciclo, na MESMA ligacao QMP.

O QMP so aceita um cliente de cada vez, por isso as teclas (que disparam o
comando no convidado) e as capturas (para apanhar o panic antes do reset) tem
de ser feitas pela mesma ligacao.

Uso:
  python tmp-qmp-run-capture.py <porta> <prefixo> <teclas> <n-capturas> [pausa]

  <teclas>   lista separada por virgulas: s,e,r,v,i,c,e,spc,minus,...
             (aceita combos com '+': ctrl+alt+u)
"""

import json
import socket
import sys
import time

STEP_SLEEP = 0.12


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


def key(command, name, down):
    return command({
        "execute": "input-send-event",
        "arguments": {"events": [
            {"type": "key", "data": {"down": down,
                                     "key": {"type": "qcode", "data": name}}}
        ]},
    })


def send_step(command, step):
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
    steps = [step for step in sys.argv[3].split(",") if step]
    count = int(sys.argv[4]) if len(sys.argv) > 4 else 120
    delay = float(sys.argv[5]) if len(sys.argv) > 5 else 0.5

    sock, command = connect(port)
    print("ligado ao QMP", port, flush=True)
    for step in steps:
        print("tecla", step, send_step(command, step), flush=True)
        time.sleep(STEP_SLEEP)

    last = None
    for index in range(count):
        shot = "{}-{:03d}.ppm".format(prefix, index)
        answer = command({"execute": "screendump",
                          "arguments": {"filename": shot}})
        if "error" in answer:
            print("captura parou em", index, answer["error"].get("desc"),
                  flush=True)
            break
        last = shot
        time.sleep(delay)
    sock.close()
    print("ultima captura:", last, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())