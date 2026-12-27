#!/usr/bin/env python3
"""Captura de ecra por QMP de um QEMU que ja' esta a correr.

Uso: python3 tmp-scrdump.py [socket-qmp] [ficheiro.ppm]
"""
import json
import socket
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/qhold.sock"
out = sys.argv[2] if len(sys.argv) > 2 else "/tmp/qshot-manual.ppm"
sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
sock.settimeout(120)
sock.connect(path)
handle = sock.makefile("rwb", buffering=0)
json.loads(handle.readline().decode())
handle.write((json.dumps({"execute": "qmp_capabilities"}) + "\n").encode())
json.loads(handle.readline().decode())
handle.write((json.dumps({"execute": "screendump",
                          "arguments": {"filename": out}}) + "\n").encode())
print(handle.readline().decode().strip())
sock.close()
print("ok", out)