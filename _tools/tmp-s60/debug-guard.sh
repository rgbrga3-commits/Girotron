#!/bin/sh
# depuracao local do guardiao (GT-S60) -- so' no WSL, nao entra na imagem.
d=/tmp/s60dbg
rm -rf "$d"
mkdir -p "$d/var/run"
SRC=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/releasetools/girotron-netinit.sh
sed -n '1,/^# 1\. driver/p' "$SRC" | sed "s#/var/run/#$d/var/run/#g" >"$d/netinit.sh"
printf '\nsleep 30\n' >>"$d/netinit.sh"
GIROTRON_NET_REQUEST=1 sh "$d/netinit.sh" &
p=$!
sleep 1
echo "--- enquanto vive (pid $p) ---"
ls -la "$d/var/run"
echo "status: $(cat "$d/var/run/girotron-net.status" 2>&1)"
kill -9 "$p"
sleep 4
echo "--- depois do SIGKILL ---"
ls -la "$d/var/run"
echo "status: $(cat "$d/var/run/girotron-net.status" 2>&1)"
echo "log:"
tail -5 "$d/var/run/girotron-net.log" 2>&1
