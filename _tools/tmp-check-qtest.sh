#!/bin/sh
echo "=== QTEST.LOG ==="
cat /tmp/qtest.log 2>&1
echo "=== PROCESSOS ==="
ps aux 2>/dev/null | grep qemu-system-i386 | grep -v grep
echo "=== FICHEIROS ==="
ls -lh /tmp/qtest* 2>&1
echo "=== SERIE (ultimas 40 linhas) ==="
tail -n 40 /tmp/qtest.ser 2>&1
