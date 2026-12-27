"""Procura no despejo de RAM do guest o estado publicado pelo vigia."""
import re
import sys

path = sys.argv[1] if len(sys.argv) > 1 else "/tmp/ram.bin"
with open(path, "rb") as handle:
    data = handle.read()
print("despejo: %s (%d MiB)" % (path, len(data) >> 20))

patterns = [
    ("vigia", rb"vigia: iteracoes/s=[0-9][^\x00\r\n]{0,300}"),
    ("secoes", rb"secoes\(ms/s\):[^\x00\r\n]{0,200}"),
    ("em R", rb"em R: pid [0-9][^\x00\r\n]{0,80}"),
    ("procs", rb"procs: [^\x00\r\n]{0,640}"),
    ("vigia-log", rb"vigia: iter/s=[^\x00\r\n]{0,160}"),
    ("loop", rb"desktop loop: iter=[0-9][^\x00\r\n]{0,160}"),
    ("heartbeat", rb"desktop heartbeat: tick50=[0-9][^\x00\r\n]{0,160}"),
]
for label, pattern in patterns:
    found = re.findall(pattern, data)
    print("== %s: %d ==" % (label, len(found)))
    for item in found[-6:]:
        print("  %s" % item.decode("latin-1"))