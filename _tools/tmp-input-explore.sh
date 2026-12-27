#!/bin/sh
set -eu
echo "== onde esta o input server =="
ls -d /root/minix-src/minix/servers/input 2>/dev/null || true
ls -d /root/minix-src/minix/drivers/hid 2>/dev/null || true
echo "== ficheiros com mousemux =="
grep -rl 'mousemux' /root/minix-src/minix --include=*.c --include=*.h 2>/dev/null || true
echo INPUT_EXPLORE_DONE