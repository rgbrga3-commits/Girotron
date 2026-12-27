#!/usr/bin/env python3
"""S57: tira um screendump do QEMU pelo monitor TCP (QMP/HMP).

Uso: python shot.py <port> <saida.ppm> [timeout]
Abre uma ligacao nova ao monitor HMP, envia `screendump` e fecha.
"""
import socket
import sys
import time


def main():
    if len(sys.argv) < 3:
        raise SystemExit(__doc__)
    port = int(sys.argv[1])
    out = sys.argv[2]
    timeout = float(sys.argv[3]) if len(sys.argv) > 3 else 10.0
    # O QEMU escreve o caminho tal como o recebe: usar / para nao haver escapes.
    path = out.replace("\\", "/")
    s = socket.create_connection(("127.0.0.1", port), timeout=timeout)
    s.settimeout(timeout)
    time.sleep(0.3)
    try:
        s.recv(65536)
    except socket.timeout:
        pass
    s.sendall(("screendump %s\n" % path).encode("ascii"))
    data = b""
    end = time.time() + timeout
    while time.time() < end:
        try:
            chunk = s.recv(65536)
        except socket.timeout:
            break
        if not chunk:
            break
        data += chunk
        if b"(qemu)" in data:
            break
    s.close()
    text = data.decode("latin-1", "replace").replace("\r", "")
    print("monitor:", " | ".join(l for l in text.split("\n") if l.strip()))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
