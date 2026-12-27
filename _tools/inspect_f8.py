from pathlib import Path
import re
P = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix")
desktop = (P / "minix/commands/girotron/girotron_desktop.c").read_text(encoding="utf-8", errors="replace")
for m in re.finditer(r'"[^"\n]*F8[^"\n]*"', desktop):
    print(repr(m.group(0)))
print("--- NTFS literais ---")
for m in re.finditer(r'"[^"\n]*NTFS[^"\n]*"', desktop):
    print(repr(m.group(0)))