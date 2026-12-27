#!/usr/bin/env python3
"""Normaliza um ficheiro para LF (remove CRLF e CR isolados)."""
import sys

path = sys.argv[1]
with open(path, "rb") as f:
    data = f.read()
data = data.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
with open(path, "wb") as f:
    f.write(data)
print("normalized", path, len(data), "bytes")