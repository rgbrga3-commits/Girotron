"""Procura um padrao (bytes, regex) no despejo de RAM: tmp-ramgrep.py <padrao> [max]"""
import re
import sys

pattern = re.compile(sys.argv[1].encode("latin-1"))
limit = int(sys.argv[2]) if len(sys.argv) > 2 else 12
with open("/tmp/ram.bin", "rb") as handle:
    data = handle.read()
found = []
for match in pattern.finditer(data):
    snippet = data[match.start():match.start() + 220]
    snippet = snippet.split(b"\x00")[0]
    found.append(snippet.decode("latin-1"))
print("ocorrencias: %d" % len(found))
for item in found[-limit:]:
    print("  " + item.replace("\n", " | ")[:220])