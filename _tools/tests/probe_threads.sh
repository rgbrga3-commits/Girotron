#!/bin/sh
S=/root/minix-src/minix/lib/libddekit/src
D=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results

cp "$S/threads.c" "$D/threads.c.txt" 2>/dev/null
cp "$S/dde.c" "$D/dde.c.txt" 2>/dev/null

echo "== threads.c: funcoes relevantes =="
grep -n 'ddekit_thread_msleep\|_ddekit_thread_wakeup_sleeping\|sleep_queue\|ddekit_thread_schedule\|struct ddekit_thread\|wakeup_time\|getticks' "$S/threads.c" | head -60

echo
echo "== dde.c: onde acorda os sleepers =="
grep -n '_ddekit_thread_wakeup_sleeping\|dispatcher\|sef_receive\|ddekit_minix_queue_msg' "$S/dde.c" | head -40

echo
echo "== tamanho =="
wc -l "$S/threads.c" "$S/dde.c"