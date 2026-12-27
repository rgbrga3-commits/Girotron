import re
from pathlib import Path

P = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix")
desktop = (P / "minix/commands/girotron/girotron_desktop.c").read_text(encoding="utf-8", errors="replace")

for needle in ("now == taskbar_clock_second",
               "strftime(text, sizeof(text), TASKBAR_CLOCK_FORMAT",
               "localtime(&now)"):
    print("%-52s %d" % (needle, desktop.count(needle)))

idx = desktop.find('open("/var/run/girotron.desktop.ready"')
print(desktop[max(0, idx - 700):idx + 500])