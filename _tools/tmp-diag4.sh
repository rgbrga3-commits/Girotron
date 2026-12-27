#!/bin/bash
S=/root/minix-src
P=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix
echo "=== driver.c: contexto do alarm (notificacao)"
sed -n '500,545p' "$S/minix/lib/libblockdriver/driver.c"
echo "=== mt: como corre o alarm callback"
grep -n -e "alarm" -e "notify" "$S/minix/lib/libblockdriver/driver_mt.c" | head -20
echo "=== printf/flush no libc do MINIX (buffer do stdout)"
grep -rn -e "define.*BUFSIZ" -e "_IOLBF" -e "line.*buffer" "$S/minix/lib/libc/stdio/" 2>/dev/null | head -10
echo "=== como o rc captura a saida do service up"
grep -n -e "service_capture" -e "filter_service_output" -e "service -c up" "$P/minix/releasetools/girotron-15b-rc.local" | head -20
echo "=== fim"
