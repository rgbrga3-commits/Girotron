"""Procura padroes no despejo de RAM /tmp/ram.bin e mostra contexto maior.

Uso: python3 tmp-ramgrep2.py <regex> [max_ocorrencias] [contexto_bytes]
"""
import re
import sys

pattern = re.compile(sys.argv[1].encode("latin-1"))
limit = int(sys.argv[2]) if len(sys.argv) > 2 else 5
size = int(sys.argv[3]) if len(sys.argv) > 3 else 420
with open("/tmp/ram.bin", "rb") as handle:
    data = handle.read()
found = []
for match in pattern.finditer(data):
    snippet = data[match.start():match.start() + size]
    found.append(snippet)
print("ocorrencias: %d" % len(found))
for item in found[-limit:]:
    text = item.decode("latin-1")
    text = "".join(ch if ch == "\n" else (ch if 32 <= ord(ch) < 127 else ".") for ch in text)
    print("-----")
    print(text)
