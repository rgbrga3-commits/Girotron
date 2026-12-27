#!/usr/bin/env python3
"""Consultas QMP usadas no ensaio S23 (estado, registos, despejo de RAM).

Uso:
    python3 tmp-s23-qmp.py <porta> status
    python3 tmp-s23-qmp.py <porta> regs
    python3 tmp-s23-qmp.py <porta> ram <ficheiro> [bytes]
"""
import json
import socket
import sys


def qmp(port):
    sock = socket.create_connection(("127.0.0.1", port), 20)
    # O pmemsave de 1 GiB demora dezenas de segundos no TCG: sem tecto depois
    # de ligar (2026-12-20).
    sock.settimeout(600)
    stream = sock.makefile("rwb", buffering=0)

    def readline():
        line = stream.readline()
        if not line:
            raise SystemExit("QMP fechou")
        return json.loads(line.decode("utf-8", "replace"))

    readline()
    stream.write(b'{"execute":"qmp_capabilities"}\n')
    readline()

    def command(payload):
        stream.write((json.dumps(payload) + "\n").encode())
        while True:
            answer = readline()
            if "event" in answer:
                continue
            return answer

    return sock, command


def main():
    port = int(sys.argv[1])
    action = sys.argv[2]
    sock, command = qmp(port)
    if action == "status":
        print(command({"execute": "query-status"}))
    elif action == "regs":
        print(command({"execute": "human-monitor-command",
                       "arguments": {"command-line": "info registers"}}))
    elif action == "ram":
        path = sys.argv[3]
        size = int(sys.argv[4]) if len(sys.argv) > 4 else 1073741824
        print(command({"execute": "pmemsave",
                       "arguments": {"val": 0, "size": size,
                                     "filename": path}}))
    sock.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())