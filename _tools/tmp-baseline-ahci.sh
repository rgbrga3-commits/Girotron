#!/bin/bash
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools || exit 1
rm -f test-results/ahbase*
setsid nohup python3 Capture-GiroTron-FatSources.py downloads/girotron-15b-eolita-noscan.img ahbase --ahci --dump-ram=test-results/ahbase-ram.bin > /tmp/ahbase-harness.log 2>&1 < /dev/null &
sleep 3
pgrep -af "Capture-GiroTron-FatSources" | head -2
echo lancado-ahbase
