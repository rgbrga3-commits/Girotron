#!/bin/sh
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix || exit 1
echo "=== 'RS failed' em todo o repo ==="
grep -rn 'RS failed' --include='*.c' --include='*.h' --include='*.patch' . 2>/dev/null | head -10
echo "=== 'not alive' em todo o repo ==="
grep -rn 'not alive' --include='*.c' --include='*.h' --include='*.patch' . 2>/dev/null | head -15
echo "=== ESDEAD (amostra) ==="
grep -rn 'ESDEAD' --include='*.c' --include='*.h' minix/servers/rs minix/lib 2>/dev/null | head -15
echo "=== service: quem faz o RS_REQ_NEW ==="
grep -rn 'RS_REQ_NEW\|rs_req_new' minix/ 2>/dev/null | head -15
