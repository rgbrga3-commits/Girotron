#!/bin/sh
set -eu
F=/root/minix-src/minix/servers/input/input.c
sed -n '320,420p' "$F"
echo INPUT_EXPLORE4_DONE