"""Compara constantes de ioctl FBIOGET_* (0x80??46 04 / 05) entre dois binarios."""
import re
import sys

for path in sys.argv[1:]:
    with open(path, "rb") as handle:
        data = handle.read()
    found = {}
    for match in re.finditer(rb"\x04\x46([\s\S])\x80", data):
        value = 0x80004604 | (match.group(1)[0] << 16)
        found[hex(value)] = found.get(hex(value), 0) + 1
    for match in re.finditer(rb"\x05\x46([\s\S])\x80", data):
        value = 0x80004605 | (match.group(1)[0] << 16)
        found[hex(value)] = found.get(hex(value), 0) + 1
    print("{}: {}".format(path, found))