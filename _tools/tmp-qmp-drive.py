#!/usr/bin/env python3
"""Conduz a interface do GiroTron por QMP num socket unix: teclas, capturas e,
no fim, o despejo da RAM do guest.

Uso:
  python3 tmp-qmp-drive.py <socket-qmp> <prefixo-capturas> <passos> [ram.bin]

`passos` e' uma lista separada por virgulas:
  - `sleep:N`    espera N segundos;
  - `meta_l`     tecla Windows (abre o dock de letras);
  - `right`      seta direita (troca a letra do dock);
  - `ret`        ENTER;
  - `s`, `o`...  letras (vao para a linha do comando do console).

Uma captura `<prefixo>-<n>.ppm` e' tirada depois de cada passo (as esperas
nao contam). No fim, se `ram.bin` for dado, grava os 1 GiB da RAM (pmemsave).
"""
import json
import socket
import sys
import time

STEP_SLEEP = 1.5


def main():
    path = sys.argv[1]
    prefix = sys.argv[2]
    steps = sys.argv[3].split(",") if len(sys.argv) > 3 else []
    ram = sys.argv[4] if len(sys.argv) > 4 else None

    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    sock.settimeout(180)
    sock.connect(path)
    stream = sock.makefile("rwb", buffering=0)

    def send(payload):
        stream.write((json.dumps(payload) + "\n").encode("ascii"))

    def read():
        line = stream.readline()
        if not line:
            raise SystemExit("QMP fechou a ligacao")
        answer = json.loads(line.decode("utf-8", "replace"))
        while "event" in answer:
            line = stream.readline()
            if not line:
                raise SystemExit("QMP fechou a ligacao")
            answer = json.loads(line.decode("utf-8", "replace"))
        return answer

    read()  # saudacao
    send({"execute": "qmp_capabilities"})
    read()

    def key(name, down):
        send({
            "execute": "input-send-event",
            "arguments": {"events": [
                {"type": "key", "data": {"down": down,
                                         "key": {"type": "qcode", "data": name}}}
            ]},
        })
        return read()

    index = 0
    for step in steps:
        if step.startswith("sleep:"):
            time.sleep(float(step.split(":", 1)[1]))
            continue
        answer = key(step, True)
        if "error" in answer:
            print("tecla %s: %s" % (step, answer["error"]), flush=True)
        answer = key(step, False)
        if "error" in answer:
            print("tecla %s: %s" % (step, answer["error"]), flush=True)
        time.sleep(STEP_SLEEP)
        index += 1
        shot = "%s-%03d.ppm" % (prefix, index)
        send({"execute": "screendump", "arguments": {"filename": shot}})
        read()
        print("captura", shot, flush=True)

    if ram:
        send({"execute": "pmemsave",
              "arguments": {"val": 0, "size": 1073741824, "filename": ram}})
        print("ram", read(), flush=True)
    sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())