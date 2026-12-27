"""Hexdump de uma regiao de um ficheiro (para inspecionar o superbloco MFS)."""
import sys

path = sys.argv[1]
start = int(sys.argv[2]) if len(sys.argv) > 2 else 1024
length = int(sys.argv[3]) if len(sys.argv) > 3 else 80

with open(path, "rb") as stream:
    stream.seek(start)
    data = stream.read(length)

for offset in range(0, len(data), 16):
    chunk = data[offset:offset + 16]
    values = " ".join("{:02x}".format(byte) for byte in chunk)
    ascii_part = "".join(chr(byte) if 32 <= byte < 127 else "." for byte in chunk)
    print("{:6d}  {:<47}  {}".format(start + offset, values, ascii_part))