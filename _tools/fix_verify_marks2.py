"""Ajusta 3 marcas do verificador que mudaram com a sonda-binario (2026-12-18)."""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools"
            r"\Verify-GiroTron-Final-Image.sh")

text = PATH.read_text(encoding="utf-8", errors="replace")
crlf = "\r\n" in text
text = text.replace("\r\n", "\n")

pairs = [
    ('"CONTROLADORES USB (girotron-hdc.log)"',
     '"CONTROLADORES USB / USBD (girotron-hdc.log)"'),
    ('for s in "FAT=%d NTFS=%d" "Goto:" "UP" "DN"; do',
     'for s in "FAT=%d NTFS=%d" "Goto" "UP" "DN"; do'),
    ('grep -F -c -- "F8 escrita NTFS" "$STRINGS"',
     'grep -F -c -- "F8 NTFS escrita" "$STRINGS"'),
]
for old, new in pairs:
    assert old in text, "nao encontrado: %r" % old
    text = text.replace(old, new)

if crlf:
    text = text.replace("\n", "\r\n")
PATH.write_text(text, encoding="utf-8", newline="")
print("verificador: 3 marcas ajustadas")