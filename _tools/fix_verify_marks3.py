"""Alinha as restantes marcas antigas do verificador com o binario actual."""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools"
            r"\Verify-GiroTron-Final-Image.sh")

text = PATH.read_text(encoding="utf-8", errors="replace")
crlf = "\r\n" in text
text = text.replace("\r\n", "\n")

pairs = [
    ("grep -aq 'menu=1 - GiroTron (VBE'",
     "grep -aq 'menu=GiroTron (VBE; HDC USB auto 0xDA)'"),
    ('"F8 escrita NTFS" "F8 so se aplica a NTFS"',
     '"F8 NTFS escrita" "F8 so se aplica a NTFS"'),
    ('"MARCADO SUJO" "nao altera o volume"',
     '"MARCADO SUJO" "nao altera o sistema"'),
    ('for s in "binario /usr/bin/sonda" "Sonda a correr (pid %d)" \\\n'
     '        "Rato: /dev/mousemux" "a interface abre na mesma, so com teclado" \\\n',
     'for s in "binario /usr/bin/sonda" "Sonda a correr (pid %d)" \\\n'
     '        "a interface abre na mesma, so com teclado" \\\n'),
]
for old, new in pairs:
    assert old in text, "nao encontrado: %r" % old[:70]
    text = text.replace(old, new)

if crlf:
    text = text.replace("\n", "\r\n")
PATH.write_text(text, encoding="utf-8", newline="")
print("verificador: marcas restantes alinhadas")