#!/usr/bin/env python3
"""Uma unica captura de ecra via QMP (screendump), sem pausas repetidas.

Uso: python tmp-qmp-shot.py saida.ppm [porta]
Le a porta QMP do QEMU arrancado com -qmp tcp:127.0.0.1:PORTA,server,nowait.
"""
import json
import socket
import sys


def main():
    out = sys.argv[1] if len(sys.argv) > 1 else "shot.ppm"
    port = int(sys.argv[2]) if len(sys.argv) > 2 else 4455

    sock = socket.create_connection(("127.0.0.1", port), timeout=15)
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
    answer = command({"execute": "screendump",
                      "arguments": {"filename": out}})
    print("screendump -> {}: {}".format(out, answer))
    sock.close()


if __name__ == "__main__":
    main()
