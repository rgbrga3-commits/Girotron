"""Ultima correccao dos testes: O_RDWR/O_WRONLY so' existem no comentario do
cabecalho do sonda.c (sobre a versao antiga). As assercoes passam a olhar
para os flags de open() em codigo ("O_RDWR |" / "O_WRONLY |")."""
from pathlib import Path

PATH = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix\_tools"
            r"\tests\test_girotron_sonda.py")

text = PATH.read_text(encoding="utf-8", errors="replace")
crlf = "\r\n" in text
text = text.replace("\r\n", "\n")

pairs = [
    (
        '        self.assertSourceLacks("/dev/c0d")\n'
        '        self.assertSourceLacks("O_RDWR")\n'
        '        self.assertSourceLacks("DIOCFLUSH(")\n',
        '        self.assertSourceLacks("/dev/c0d")\n'
        '        self.assertSourceLacks("O_RDWR |")\n'
        '        self.assertSourceLacks("O_WRONLY |")\n'
        '        self.assertSourceLacks("DIOCFLUSH(")\n',
    ),
    (
        '        self.assertSourceContains("O_RDONLY | O_NONBLOCK")\n'
        '        self.assertSourceLacks("O_WRONLY")\n'
        '        self.assertSourceLacks("O_RDWR")\n',
        '        self.assertSourceContains("O_RDONLY | O_NONBLOCK")\n'
        '        self.assertSourceLacks("O_WRONLY |")\n'
        '        self.assertSourceLacks("O_RDWR |")\n',
    ),
]
for old, new in pairs:
    assert old in text, "nao encontrado: %r" % old[:60]
    text = text.replace(old, new)

if crlf:
    text = text.replace("\n", "\r\n")
PATH.write_text(text, encoding="utf-8", newline="")
print("testes: flags de open() verificados em codigo")