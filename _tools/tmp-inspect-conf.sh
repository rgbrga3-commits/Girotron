#!/bin/sh
# S44Q (2026-12-22): mostra as configuracoes de rede que estao DENTRO da imagem
# entregavel (RAM-root): /etc/inet.conf, /etc/system.conf (rede) e
# /etc/system.conf.d/{inet,e1000,rtl8169,rtl8139,pci}.
# Saida para _tools/tmp-conf-out.txt (ficheiro no lado Windows).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
IMG=$T/downloads/girotron-15b-llama2-final-menu7-model.img
OUT=$T/tmp-conf-out.txt
MFS=/tmp/s44q-root.mfs
rm -f "$MFS"
python3 "$T/Patch-GiroTron-MemoryModule.py" --extract "$IMG" "$MFS" > "$OUT" 2>&1
python3 - "$MFS" >> "$OUT" 2>&1 <<'PY'
import importlib.util, sys
spec = importlib.util.spec_from_file_location(
    "rr", "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)
f = open(sys.argv[1], "rb")
sb = rr.read_super(f)

def show(p):
    print("===== %s =====" % p)
    try:
        data = rr.read_file(f, sb, rr.resolve(f, sb, p))
        print(data.decode("latin-1").replace("\r", ""))
    except Exception as exc:
        print("ERRO:", exc)

for p in ("etc/inet.conf", "etc/system.conf.d/inet", "etc/system.conf.d/e1000",
          "etc/system.conf.d/rtl8169", "etc/system.conf.d/rtl8139",
          "etc/system.conf.d/pci", "etc/system.conf.d/ip", "etc/hosts",
          "etc/resolv.conf", "etc/dhcpd.conf", "etc/girotron-net-pci"):
    show(p)

# listagem de /etc/system.conf.d e /service
def ls(p):
    print("===== ls %s =====" % p)
    try:
        ent = rr.list_dir(f, sb, rr.resolve(f, sb, p))
        print(" ".join(sorted(ent)))
    except Exception as exc:
        print("ERRO:", exc)

for d in ("etc/system.conf.d", "service"):
    ls(d)
PY
# system.conf (tem de ser grande; mostra so' o que interessa: inet/e1000/pci/ipc)
python3 - "$MFS" >> "$OUT" 2>&1 <<'PY'
import importlib.util, sys, re
spec = importlib.util.spec_from_file_location(
    "rr", "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/Patch-GiroTron-RamRootFile.py")
rr = importlib.util.module_from_spec(spec)
spec.loader.exec_module(rr)
f = open(sys.argv[1], "rb")
sb = rr.read_super(f)
data = rr.read_file(f, sb, rr.resolve(f, sb, "etc/system.conf")).decode("latin-1")
print("===== etc/system.conf (%d bytes) =====" % len(data))
# blocos que interessam
keep = ("inet", "e1000", "rtl8169", "rtl8139", "pci", "virtio_net", "ip ", "eth0")
blocks = re.split(r"\n(?=service )", data)
for b in blocks:
    head = b.split("\n", 1)[0]
    if any(k in head for k in keep):
        print(b.rstrip())
        print("-----")
PY
echo "fim -> $OUT"
