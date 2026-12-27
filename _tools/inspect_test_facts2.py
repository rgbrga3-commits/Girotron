import re
from pathlib import Path

P = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix")
sonda = (P / "minix/commands/girotron_sonda/sonda.c").read_text(encoding="utf-8", errors="replace")
rc = (P / "minix/releasetools/girotron_x86.rc").read_text(encoding="utf-8", errors="replace")
desktop = (P / "minix/commands/girotron/girotron_desktop.c").read_text(encoding="utf-8", errors="replace")

for name, text in (("sonda.c", sonda), ("rc", rc)):
    idx = text.find("fork(")
    if idx >= 0:
        print("== fork( em", name, "==")
        print(text[max(0, idx - 120):idx + 80])
print("== /bin/ps no rc ==")
for k, line in enumerate(rc.split("\n")):
    if "/bin/ps" in line:
        print(k + 1, ":", line)
print("== desktop.ready no desktop ==")
for k, line in enumerate(desktop.split("\n")):
    if "desktop.ready" in line:
        print(k + 1, ":", line.strip()[:140])
print("== rc terminal guards ==")
for needle in ("girotron_terminal_sink=", "--desktop >/dev/tty00", "--vga-ui </dev/tty00"):
    print(needle, rc.count(needle))