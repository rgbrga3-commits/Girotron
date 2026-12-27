#!/usr/bin/env python3
"""S57: espera o marcador no serial e tira screendumps seguidos (sequencia).

Uso: python seq.py <port> <ser.txt> <marcador> <outdir> [n] [intervalo]

Quando o serial tiver o marcador, acorda o protetor de ecra (sendkey) e grava
shot-000.ppm, shot-001.ppm, ... a cada `intervalo` segundos.
"""
import socket
import sys
import time
from pathlib import Path


def main():
    if len(sys.argv) < 5:
        raise SystemExit(__doc__)
    port = int(sys.argv[1])
    ser = Path(sys.argv[2])
    marca = sys.argv[3]
    outdir = Path(sys.argv[4])
    n = int(sys.argv[5]) if len(sys.argv) > 5 else 40
    dt = float(sys.argv[6]) if len(sys.argv) > 6 else 1.5
    outdir.mkdir(parents=True, exist_ok=True)
    t0 = time.time()
    while time.time() - t0 < 600:
        if ser.exists() and marca.encode() in ser.read_bytes():
            break
        time.sleep(1)
    else:
        raise SystemExit("marcador nao apareceu: %s" % marca)
    print("marcador visto ao fim de %.0f s" % (time.time() - t0))

    s = socket.create_connection(("127.0.0.1", port), timeout=10)
    s.settimeout(1.0)

    def cmd(texto, espera=0.3):
        s.sendall((texto + "\n").encode("ascii"))
        time.sleep(espera)
        try:
            s.recv(65536)
        except socket.timeout:
            pass

    try:
        s.recv(65536)
    except socket.timeout:
        pass
    # Acorda o protetor de ecra (o netinit corre 90 s depois do desktop).
    for k in ("sendkey shift", "sendkey ret", "sendkey esc", "sendkey a"):
        cmd(k, 0.4)
    for i in range(n):
        alvo = (outdir / ("shot-%03d.ppm" % i)).as_posix()
        cmd("screendump " + alvo, 0.4)
        time.sleep(dt)
    s.close()
    print("gravados %d shots em %s" % (n, outdir))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
