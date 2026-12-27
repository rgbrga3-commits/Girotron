#!/usr/bin/env python3
"""S58: espera o marcador NETDIAG no serial e tira screendumps do QEMU.

Uso: python shotloop.py <port> <ser.txt> <outdir> [n] [intervalo]
"""
import socket
import sys
import time
from pathlib import Path


def ler(path):
    try:
        with open(path, "rb") as f:
            return f.read()
    except OSError:
        return b""


def main():
    port = int(sys.argv[1])
    ser = Path(sys.argv[2])
    outdir = Path(sys.argv[3])
    n = int(sys.argv[4]) if len(sys.argv) > 4 else 10
    dt = float(sys.argv[5]) if len(sys.argv) > 5 else 8.0
    outdir.mkdir(parents=True, exist_ok=True)
    t0 = time.time()
    while time.time() - t0 < 600:
        if b"NETDIAG" in ler(ser):
            break
        time.sleep(2)
    print("NETDIAG visto ao fim de %.0f s" % (time.time() - t0))
    s = socket.create_connection(("127.0.0.1", port), timeout=10)
    s.settimeout(1.0)
    for i in range(n):
        alvo = (outdir / ("s58-%02d.ppm" % i)).resolve()
        s.sendall(("screendump %s\n" % str(alvo).replace("\\", "/")).encode())
        time.sleep(0.5)
        try:
            s.recv(65536)
        except socket.timeout:
            pass
        print("shot", i, alvo.exists(), alvo.stat().st_size if alvo.exists() else 0)
        time.sleep(dt)
    s.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
