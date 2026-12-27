import re
from pathlib import Path

P = Path(r"C:\Users\Windows\Downloads\projetos\girotron-minix")
desktop = (P / "minix/commands/girotron/girotron_desktop.c").read_text(encoding="utf-8", errors="replace")
sonda = (P / "minix/commands/girotron_sonda/sonda.c").read_text(encoding="utf-8", errors="replace")
rc = (P / "minix/releasetools/girotron_x86.rc").read_text(encoding="utf-8", errors="replace")

print("== factos no desktop ==")
for needle in ("entrada sem eventos ha", "keyboard_idle_last_report + 30",
               'stat("/var/run/girotron.desktop.ready", &info)',
               "desktop.ready", "taskbar_clock_tick();",
               "#define TASKBAR_CLOCK_FORMAT", "GIROTRON  |  VBE",
               "girotron-status.log", "girotron-hdc.log"):
    print("%-52s %d" % (needle, desktop.count(needle)))

print("== factos no sonda.c ==")
for needle in ("fork(", "alarm(", "sleep(", "O_WRONLY", "$Bitmap", "gntfs",
               "SONDA_COUNT_LIMIT_CLUSTERS", "sonda_report_length",
               '"/var/run/girotron-usb.request"', "S_ISFIFO(info.st_mode)",
               "/dev/tty00", "/dev/console", "VEREDICTO", "probe->driver_absent",
               "/var/run/girotron-pci-init.log", "/var/run/girotron-boot.log",
               "/var/run/girotron-hdc.log", "/var/run/devmand-debug.log",
               "/var/run/girotron-usb-hid.log", "ausente (errno %d)"):
    print("%-52s %d" % (needle, sonda.count(needle)))

print("== caminhos sonda_logs ==")
logs = re.search(r"static const sonda_log_t sonda_logs\[\] = \{(.*?)\n\};", sonda, re.S)
paths = re.findall(r'"(/var/run/[^"]+)"', logs.group(1))
print(len(paths))
for path in paths:
    print("  %-40s rc=%d desktop=%d" % (path, rc.count(path), desktop.count(path)))

print("== caminhos sonda_statuses ==")
st = re.search(r"static const sonda_status_t sonda_statuses\[\] = \{(.*?)\n\};", sonda, re.S)
spaths = re.findall(r'"(/var/run/[^"]+)"', st.group(1))
print(len(spaths))
for path in spaths:
    print("  %-40s rc=%d desktop=%d" % (path, rc.count(path), desktop.count(path)))

print("== rc: timeouts ==")
for needle in ("/var/run/girotron-timeout-${timeout_command_pid}.cancel",
               "/var/run/girotron-timeout-${timeout_command_pid}.expired",
               "/bin/ps", "GiroTron: processos:"):
    print("%-58s %d" % (needle, rc.count(needle)))