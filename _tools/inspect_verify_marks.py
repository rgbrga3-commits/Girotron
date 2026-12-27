from pathlib import Path
import re
P = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix")
desktop = (P / "minix/commands/girotron/girotron_desktop.c").read_text(encoding="utf-8", errors="replace")
print("== Rato ==")
for m in re.finditer(r'"[^"\n]*Rato[^"\n]*"', desktop):
    print(repr(m.group(0)))
print("== mousemux ==")
for m in re.finditer(r'"[^"\n]*mousemux[^"\n]*"', desktop):
    print(repr(m.group(0)))
print("== altera ==")
for m in re.finditer(r'"[^"\n]*altera[^"\n]*"', desktop):
    print(repr(m.group(0)))
print("== entrada completa ==")
for m in re.finditer(r'"[^"\n]*entrada completa[^"\n]*"', desktop):
    print(repr(m.group(0)))
print("== interface abre ==")
for m in re.finditer(r'"[^"\n]*interface abre[^"\n]*"', desktop):
    print(repr(m.group(0)))