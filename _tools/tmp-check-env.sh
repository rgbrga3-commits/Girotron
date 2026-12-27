#!/bin/sh
echo "=== quem sou / onde ==="
whoami; pwd
echo "=== ppms em /tmp (ultimos 10) ==="
ls -lt /tmp/*.ppm 2>&1 | head -10
echo "=== ambiente WSL ==="
cat /etc/os-release 2>&1 | head -3
which qemu-system-i386 2>&1
which python3 2>&1
echo "=== ultimo log de teste conhecido ==="
ls -lt /tmp/*.log 2>&1 | head -5
