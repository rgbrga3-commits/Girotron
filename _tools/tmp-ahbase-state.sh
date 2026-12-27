#!/bin/bash
echo "=== QEMU"
pgrep -af qemu-system || echo sem-qemu
echo "=== HARNESS py"
pgrep -af Capture-GiroTron || echo sem-harness
echo "=== LOG harness"
cat /tmp/ahbase-harness.log 2>/dev/null
echo "=== QEMU err"
cat /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/ahbase.qemu.err 2>/dev/null
echo "=== SERIAL (bytes)"
wc -c /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/ahbase.serial.log 2>/dev/null
tail -30 /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/ahbase.serial.log 2>/dev/null
