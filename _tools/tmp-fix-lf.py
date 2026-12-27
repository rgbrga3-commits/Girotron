#!/usr/bin/env python3
import sys

for path in sys.argv[1:]:
    data = open(path, "rb").read()
    out = data.replace(b"\r\n", b"\n").replace(b"\r", b"\n")
    open(path, "wb").write(out)
    print(path, "CR removidos:", data.count(b"\r"))
