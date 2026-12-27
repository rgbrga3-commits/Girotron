import re
from pathlib import Path
P = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\downloads\girotron-15b-llama2-final-menu7-model.img")
with open(P, "rb") as handle:
    head = handle.read(2 * 1024 * 1024)
for m in re.finditer(rb"[ -~]{12,}", head):
    text = m.group(0).decode("latin-1")
    if "menu=" in text or "GiroTron" in text:
        print(repr(text[:200]))