#!/bin/sh
# tmp-launch-build.sh - lanca o build com setsid (sobrevive a sessao WSL)
rm -f /tmp/deliv31.log /tmp/deliv31.done
setsid sh /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/tmp-make-deliverable.sh > /tmp/deliv31.log 2>&1 < /dev/null &
echo "pid=$!"
sleep 15
echo "===PROCS apos 15s==="; ps -ef | grep -e deliverable -e nbmake | grep -v grep
echo "===LOG==="; ls -l /tmp/deliv31.log; wc -l /tmp/deliv31.log; head -n 15 /tmp/deliv31.log
