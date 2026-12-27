#!/bin/sh
# S44R: procura no codigo do RS e do service as regras de ipc e -dev.
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OUT=$T/tmp-rs-out.txt
SRC=/root/minix-src/minix
{
  echo "== ficheiros =="
  ls -la "$SRC/servers/rs/" 2>&1 | head -40
  echo "== grep ipc em servers/rs =="
  grep -n "ipc" "$SRC"/servers/rs/*.c 2>&1 | head -120
  echo "== grep -dev em commands/service =="
  grep -n "dev" "$SRC"/commands/service/*.c 2>&1 | head -120
  echo "== system.conf: servicos com ipc =="
  grep -n "^service\|ipc\|uid\|system" "$SRC/../minix/releasetools/minix_x86.system.conf" 2>&1 | head -20
} > "$OUT" 2>&1
echo fim >> "$OUT"
