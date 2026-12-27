#!/bin/sh
# S44X: do_getinfo (copia/val_len) + CONFIG_MAX_CPUS + sys_getinfo (nonpae).
T=/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools
OUT=$T/tmp-s44x-report.txt
N=/root/minix-nonpae-fix-ps2/minix
{
    echo "== 1. do_getinfo: fim do switch + copia =="
    grep -n 'val_len\|sys_datacopy\|E2BIG\|val_ptr\|GET_CPUINFO' \
        $N/kernel/system/do_getinfo.c
    echo "== 2. do_getinfo linhas 90-200 =="
    sed -n '90,200p' $N/kernel/system/do_getinfo.c
    echo "== 3. CONFIG_MAX_CPUS (nonpae) =="
    grep -rn 'define CONFIG_MAX_CPUS' $N/include $N/kernel 2>/dev/null
    echo "== 4. sys_getinfo implementacao (nonpae) =="
    grep -rln 'm_lsys_krn_sys_getinfo' $N/lib/libsys/ 2>/dev/null
    echo "== 5. cpu_info no kernel =="
    grep -rn 'struct cpu_info cpu_info\|cpu_info\[' $N/kernel/ | head -10
} > "$OUT" 2>&1
echo "relatorio ok"
