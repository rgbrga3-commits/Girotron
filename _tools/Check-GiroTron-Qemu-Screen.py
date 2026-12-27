#!/usr/bin/env python3
"""Tira uma captura do QEMU de teste pelo monitor e escreve um PNG.

Serve para ver, a qualquer momento, onde esta o arranque/interface quando o
teste automatico ainda nao chegou a captura:

    python3 Check-GiroTron-Qemu-Screen.py [prefixo-do-png]
"""

import socket
import subprocess
import sys
import time
from pathlib import Path

TOOLS = Path(__file__).resolve().parent
MONITOR = "/tmp/girotron-eolita-mon.sock"


def main(argv):
    name = argv[1] if len(argv) > 1 else "check"
    target = TOOLS / "test-results" / (name + ".ppm")
    sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
    sock.settimeout(10)
    sock.connect(MONITOR)
    time.sleep(0.5)
    sock.recv(65536)
    sock.sendall(("screendump {}\n".format(target)).encode())
    time.sleep(1.5)
    sock.recv(65536)
    sock.close()
    print("captura: {} ({} bytes)".format(target, target.stat().st_size))
    subprocess.run(["python3", str(TOOLS / "PpmToPng.py"), str(target)],
        check=True)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
