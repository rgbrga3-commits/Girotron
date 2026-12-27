#!/usr/bin/env python3
"""Envia comandos HMP (monitor do QEMU) para um socket unix.

Uso: python3 tmp-hmp.py <socket-monitor> "comando" ["comando" ...]

O HMP responde "(qemu) " e, para `sendkey`, nao devolve erro quando a tecla
existe. Este utilitario serve para comparar o caminho do HMP (sendkey) com o
do QMP (input-send-event) quando uma tecla nao chega ao guest.
"""
import socket
import sys
import time


def main():
    path = sys.argv[1]
    commands = sys.argv[2:]
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    sock.settimeout(5)
    sock.connect(path)
    time.sleep(0.3)

    def drain():
        text = ""
        while True:
            try:
                chunk = sock.recv(65536)
            except socket.timeout:
                break
            if not chunk:
                break
            text += chunk.decode("latin-1", "replace")
            if len(chunk) < 65536:
                break
        return text.replace("\r", " ").replace("\n", " ").strip()

    print("saudacao:", drain()[:120])
    for command in commands:
        sock.sendall((command + "\n").encode("latin-1"))
        time.sleep(0.5)
        print("%-24s -> %s" % (command, drain()[:160]))
    sock.close()
    return 0


if __name__ == "__main__":
    sys.exit(main())