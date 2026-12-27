"""Extrai os numeros FBIOGET_VSCREENINFO/FSCREENINFO (grupo 'V') de um binario."""
import re
import sys

for path in sys.argv[1:]:
    with open(path, "rb") as handle:
        data = handle.read()
    values = set()
    for match in re.finditer(rb"\x01\x56(.)\x80", data, re.S):
        values.add(0x80000000 | (match.group(1)[0] << 16) | 0x5601)
    for match in re.finditer(rb"\x03\x56(.)\x80", data, re.S):
        values.add(0x80000000 | (match.group(1)[0] << 16) | 0x5603)
    print("{}: {}".format(path, ", ".join(
        "0x{:08x}".format(value) for value in sorted(values))))