"""Remove CR de ficheiros de texto (scripts escritos no Windows)."""
import sys
from pathlib import Path

for name in sys.argv[1:]:
    path = Path(name)
    data = path.read_bytes()
    if b"\r" in data:
        path.write_bytes(data.replace(b"\r\n", b"\n").replace(b"\r", b"\n"))
        print("CR removido:", name)
    else:
        print("sem CR:", name)