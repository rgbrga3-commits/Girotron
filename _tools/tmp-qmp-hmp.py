#!/usr/bin/env python3
"""Envia comandos HMP (monitor) pela ligacao QMP.

Uso: python3 tmp-qmp-hmp.py <porta> "comando" ["comando2" ...]
Serve para `info mice`, `mouse_set N` e `mouse_move dx dy` -- os eventos
`input-send-event` relativos nao chegam ao rato USB do GiroTron.
"""
import json
import socket
import sys
import time


def connect(port):
    sock = socket.create_connection(("127.0.0.1", port), timeout=20)
    stream = sock.makefile("rwb", buffering=0)

    def readline():
        line = stream.readline()
        if not line:
            raise SystemExit("QMP fechou a ligacao")
        return json.loads(line.decode("utf-8", "replace"))

    def command(payload):
        stream.write((json.dumps(payload) + "\n").encode("ascii"))
        while True:
            answer = readline()
            if "event" in answer:
                continue
            return answer

    command({"execute": "qmp_capabilities"})
    return sock, command


def main():
    port = int(sys.argv[1])
    sock, command = connect(port)
    for line in sys.argv[2:]:
        answer = command({"execute": "human-monitor-command",
                          "arguments": {"command-line": line}})
        print(">>", line)
        print(json.dumps(answer)[:2000])
        time.sleep(0.2)
    sock.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())