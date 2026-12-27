"""Converte um texto para CRLF uniforme (os .md do projeto usam CRLF)."""
import sys
from pathlib import Path

for name in sys.argv[1:]:
    path = Path(name)
    text = path.read_text(encoding="utf-8")
    text = text.replace("\r\n", "\n").replace("\n", "\r\n")
    path.write_text(text, encoding="utf-8", newline="")
    print("CRLF:", name)