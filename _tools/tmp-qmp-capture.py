#!/usr/bin/env python3
"""Captura o ecra (QMP screendump) em ciclo, para apanhar o panic antes do reset.

Uso: python tmp-qmp-capture.py <porta-qmp> <prefixo> <n> [intervalo-segundos]

Guarda <prefixo>-000.ppm, <prefixo>-001.ppm, ... Deixa de gravar quando o QMP
deixa de responder (a VM parou), preservando a ultima imagem.
"""

import json
import socket
import sys
import time


def connect(port):
    sock = socket.create_connection(("127.0.0.1", port), 5)
    stream = sock.makefile("rwb", buffering=0)

    def readline():
        line = stream.readline()
        if not line:
            raise ConnectionError("QMP fechou")
        return json.loads(line.decode("utf-8", "replace"))

    readline()                      # saudacao
    stream.write(json.dumps({"execute": "qmp_capabilities"}).encode() + b"\n")
    readline()

    def command(payload):
        stream.write(json.dumps(payload).encode() + b"\n")
        while True:
            answer = readline()
            if "return" in answer or "error" in answer:
                return answer

    return sock, command


def main():
    port = int(sys.argv[1])
    prefix = sys.argv[2]
    count = int(sys.argv[3])
    delay = float(sys.argv[4]) if len(sys.argv) > 4 else 0.6
    ring = int(sys.argv[5]) if len(sys.argv) > 5 else 0

    sock, command = connect(port)
    last = None
    for index in range(count):
        if ring > 0:
            shot = "{}-{:02d}.ppm".format(prefix, index % ring)
        else:
            shot = "{}-{:03d}.ppm".format(prefix, index)
        answer = command({"execute": "screendump", "arguments": {"filename": shot}})
        if "error" in answer:
            print("para em", index, answer["error"].get("desc"), flush=True)
            break
        last = shot
        time.sleep(delay)
    sock.close()
    print("ultima captura:", last, flush=True)
    return 0


if __name__ == "__main__":
    sys.exit(main())