#!/usr/bin/env python3
"""S48: tira um screendump pelo monitor do QEMU sem fechar o QEMU.

Uso: python shot.py <porta> <ficheiro.ppm> [<comando monitor>]
"""
import socket
import sys
import time

port = int(sys.argv[1])
out = sys.argv[2]
extra = sys.argv[3] if len(sys.argv) > 3 else None

s = socket.create_connection(("127.0.0.1", port), 5)
s.settimeout(2)


def drain():
    data = b""
    end = time.time() + 1.0
    while time.time() < end:
        try:
            chunk = s.recv(65536)
        except socket.timeout:
            break
        if not chunk:
            break
        data += chunk
    return data


drain()
s.sendall(("screendump %s\n" % out).encode())
time.sleep(1.5)
print(drain().decode("latin-1", "replace"))
if extra:
    s.sendall((extra + "\n").encode())
    time.sleep(1.0)
    print(drain().decode("latin-1", "replace"))
s.close()
