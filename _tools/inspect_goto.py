from pathlib import Path
import re
P = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix")
desktop = (P / "minix/commands/girotron/girotron_desktop.c").read_text(encoding="utf-8", errors="replace")
for k, line in enumerate(desktop.split("\n")):
    if "Goto" in line:
        print(k + 1, ":", line.strip()[:150])
print("== literais ==")
for m in re.finditer(r'"(Goto[^"]*)"', desktop):
    print(repr(m.group(0)))