#!/bin/sh
set -eu
echo "== ficheiros =="
ls /root/minix-src/minix/servers/input
echo "== grep mux =="
grep -rn 'mux' /root/minix-src/minix/servers/input | head -40 || true
echo INPUT_EXPLORE2_DONE