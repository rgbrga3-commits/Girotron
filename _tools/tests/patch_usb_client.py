import io
import re

path = (r"C:\Users\Windows\Downloads\projetos\girotron-minix\minix\lib"
        r"\libddekit\src\usb_client.c")

with io.open(path, "r", encoding="utf-8", newline="") as handle:
    source = handle.read()

# O ficheiro tem fins de linha mistos (CRLF e alguns LF), por isso o padrao
# aceita ambos.
pattern = re.compile(
    r"\tres = usb_send_urb\(mx_urb\);\r?\n"
    r"\tif \(res != 0\) \{\r?\n"
    r"\t\tclient_errors\+\+;\r?\n"
    r"\t\tclient_stats_write\(\);\r?\n"
    r"\t\}\r?\n"
    r"\treturn res;")

replacement = (
    "\tres = usb_send_urb(mx_urb);\r\n"
    "\tif (res != 0)\r\n"
    "\t\tclient_errors++;\r\n"
    "\tclient_sends_done++;\r\n"
    "\tif (client_sends_done == 1 || (client_sends_done & 0xff) == 0 ||\r\n"
    "\t\t\tres != 0)\r\n"
    "\t\tclient_stats_write();\r\n"
    "\treturn res;")

updated, count = pattern.subn(replacement, source, count=1)
if count != 1:
    raise SystemExit("substituicoes: %d (esperado 1)" % count)

with io.open(path, "w", encoding="utf-8", newline="") as handle:
    handle.write(updated)

print("usb_client.c patched")