#!/usr/bin/env python3
"""Mostra os pacotes de um pcap do filter-dump do QEMU (S44)."""
import struct
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/s44.pcap"
data = open(path, "rb").read()
print("bytes:", len(data))
if len(data) < 24:
    raise SystemExit(0)
off = 24
while off + 16 <= len(data):
    ts, tu, incl, orig = struct.unpack("<IIII", data[off:off + 16])
    pkt = data[off + 16:off + 16 + incl]
    dst = ":".join("%02x" % b for b in pkt[0:6])
    src = ":".join("%02x" % b for b in pkt[6:12])
    et = pkt[12:14].hex()
    body = pkt[14:14 + 48].hex()
    print("pkt len=%d %s -> %s type=%s %s" % (incl, src, dst, et, body))
    off += 16 + incl
