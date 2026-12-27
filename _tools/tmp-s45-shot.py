#!/usr/bin/env python3
"""S45: pede um screendump ao monitor QEMU (tcp 5612) do ensaio do Windows."""
import socket
import sys
import time

PORT = int(sys.argv[1]) if len(sys.argv) > 1 else 5612
OUT = sys.argv[2] if len(sys.argv) > 2 else "C:/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-s45/qwin.ppm"
s = socket.create_connection(("127.0.0.1", PORT), 10)
s.settimeout(5)
try:
    banner = s.recv(4096)
except socket.timeout:
    banner = b""
print("banner:", banner[:120])
s.sendall(("screendump %s\n" % OUT).encode())
time.sleep(2)
try:
    print("resp:", s.recv(4096)[:200])
except socket.timeout:
    print("resp: (sem resposta)")
s.close()
