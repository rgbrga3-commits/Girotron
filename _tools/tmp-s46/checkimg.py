#!/usr/bin/env python3
"""Verifica o netinit/rc.local na RAM-root extraida (S46)."""
import hashlib
import importlib.util
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
TOOLS = os.path.dirname(HERE)
spec = importlib.util.spec_from_file_location(
    "rr", os.path.join(TOOLS, "Patch-GiroTron-RamRootFile.py"))
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)

f = open(sys.argv[1], "rb")
sb = rr.read_super(f)
for path in sys.argv[2:]:
    data = rr.read_file(f, sb, rr.resolve(f, sb, path))
    print("%-28s %7d  %s" % (path, len(data),
                             hashlib.sha256(data).hexdigest()))
    if path.endswith("netinit"):
        print("   -label _0 :", b'-label "${cand}_0"' in data)
        print("   hostaddr  :", b"hostaddr -e -E /dev/eth0" in data)
        print("   dhcpd -d1 :", b"dhcpd -d1 &" in data)
        print("   CRLF      :", data.count(b"\r\n"))
