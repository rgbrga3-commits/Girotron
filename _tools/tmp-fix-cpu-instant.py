#!/usr/bin/env python3
"""CPU instantaneo por processo (delta) + loop desde a abertura."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# procs_refresh: duas leituras a ~0.5s, %CPU = delta(utime+stime)/delta_hz
s = data.rfind("static void procs_refresh(")
e = data.find("\n}\n", s)
assert s >= 0 and e >= 0, "procs_refresh nao encontrada"
e += 2
new = r'''static void procs_refresh(struct app_window *window)
{
    /* Lista REAL de /proc com %CPU INSTANTANEO: o filho le utime+stime de
     * cada /proc/<pid>/stat, dorme 0.5s e rele; %CPU = delta/hz. RSS vem da
     * mesma linha (campo 24). Reserva: ps -e. Loop automatico via util_poll. */
    util_start_child(window, 2, UTIL_PROCS_PATH,
        "if [ ! -d /proc ]; then "
        "/bin/service -c up /service/procfs >/dev/null 2>&1; "
        "mkdir -p /proc 2>/dev/null; "
        "mount -t procfs -o rslabel=procfs none /proc >/dev/null 2>&1 || true; "
        "service refresh pci >/dev/null 2>&1; sleep 1; fi; "
        "hz=$(getconf CLK_TCK 2>/dev/null || echo 100); "
        "echo 'PID ESTADO %CPU %MEM(KB) COMANDO'; "
        "for d in /proc/[0-9]*; do [ -d \"$d\" ] || continue; "
        "pid=${d#/proc/}; comm=$(cat $d/comm 2>/dev/null); "
        "set -- $(cat $d/stat 2>/dev/null); "
        "echo \"$pid $3 $(( $14+$15 )) $(( $24*4 )) $comm\"; "
        "done > /tmp/.procs1; sleep 1; "
        "for d in /proc/[0-9]*; do [ -d \"$d\" ] || continue; "
        "pid=${d#/proc/}; comm=$(cat $d/comm 2>/dev/null); "
        "set -- $(cat $d/stat 2>/dev/null); "
        "old=$(awk -v p=$pid '$1==p{print $4}' /tmp/.procs1); "
        "now=$(( $14+$15 )); d=$(( now-old )); "
        "[ $d -lt 0 ] && d=0; "
        "cpu=$(( d*100 / (hz>0?hz:100) )); "
        "mem=$(( $24*4 )); "
        "[ -n \"$comm\" ] && echo \"$pid $3 $cpu $mem $comm\"; "
        "done | sort -n | head -60; "
        "ps -e 2>/dev/null | head -20");
}
'''
data = data[:s] + new + data[e:]

# loop desde a abertura: open_window arranca a 1a leitura Status/Procs
anchor = "    if (app == APP_TERMINAL)\n        console_reset(slot);"
i = data.find(anchor)
assert i >= 0, "ancora open_window nao encontrada"
insert = anchor + """
    if (app == APP_STATUS)
        status_refresh(&windows[slot]);
    if (app == APP_PROCS)
        procs_refresh(&windows[slot]);"""
data = data[:i] + insert + data[i+len(anchor):]

open(PATH, "wb").write(data.encode("utf-8"))
print("cpu instantaneo + loop a abrir aplicados; linhas:", data.count("\n"))
