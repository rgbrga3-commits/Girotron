#!/usr/bin/env python3
"""Loop automatico 1s no Status/Processos + SMP/memoria via /proc."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# 1) procs_refresh: PID ESTADO %CPU %MEM COMANDO via /proc (utime+stime, rss)
old_procs = '''    util_start_child(window, 2, UTIL_PROCS_PATH,
        "if [ ! -d /proc ]; then "
        "/bin/service -c up /service/procfs >/dev/null 2>&1; "
        "mkdir -p /proc 2>/dev/null; "
        "mount -t procfs -o rslabel=procfs none /proc >/dev/null 2>&1 || true; "
        "service refresh pci >/dev/null 2>&1; sleep 1; fi; "
        "echo 'PID ESTADO COMANDO'; "
        "for d in /proc/[0-9]*; do "
        "[ -d \\"$d\\" ] || continue; pid=${d#/proc/}; "
        "comm=$(cat $d/comm 2>/dev/null); "
        "st=$(cat $d/stat 2>/dev/null | awk '{print $3}'); "
        "[ -n \\"$comm\\" ] && echo \\"$pid $st $comm\\"; "
        "done | sort -n | head -60; "
        "ps -e 2>/dev/null | head -20");'''
new_procs = '''    util_start_child(window, 2, UTIL_PROCS_PATH,
        "if [ ! -d /proc ]; then "
        "/bin/service -c up /service/procfs >/dev/null 2>&1; "
        "mkdir -p /proc 2>/dev/null; "
        "mount -t procfs -o rslabel=procfs none /proc >/dev/null 2>&1 || true; "
        "service refresh pci >/dev/null 2>&1; sleep 1; fi; "
        "hz=$(getconf CLK_TCK 2>/dev/null || echo 100); "
        "tot=$(cat /proc/meminfo 2>/dev/null | head -1 | awk '{print $2}'); "
        "echo 'PID ESTADO %CPU %MEM(KB) COMANDO'; "
        "for d in /proc/[0-9]*; do "
        "[ -d \\"$d\\" ] || continue; pid=${d#/proc/}; "
        "comm=$(cat $d/comm 2>/dev/null); "
        "set -- $(cat $d/stat 2>/dev/null); st=$3; ut=$14; sti=$15; rss=$24; "
        "cpu=$(( (ut+sti) * 100 / (hz>0?hz:100) )); "
        "mem=$(( rss * 4096 / 1024 )); "
        "[ -n \\"$comm\\" ] && echo \\"$pid $st $cpu $mem $comm\\"; "
        "done | sort -n | head -60; "
        "ps -e 2>/dev/null | head -20");'''
assert old_procs in data, "procs_refresh antigo nao encontrado"
data = data.replace(old_procs, new_procs, 1)

# 2) status_refresh: linhas SMP por CPU (cpu0..cpuN do /proc/stat) + meminfo
old_cpu = '''        "echo \\"MEM: $mi\\"; echo \\"CPU: $ps\\"; "'''
new_cpu = '''        "echo \\"MEM: $mi\\"; echo \\"CPU: $ps\\"; "
        "grep -E '^cpu[0-9]' /proc/stat 2>/dev/null | while read c a b cc d e f g h i j; do "
        "t=$((a+b+cc+d+e+f+g+h+i+j)); id=$d; "
        "echo \\\"$c total=$t idle=$id\\\"; done; "'''
assert old_cpu in data, "ancora cpu nao encontrada"
data = data.replace(old_cpu, new_cpu, 1)

# 3) loop automatico: util_poll relanca a leitura a cada ~1s nas janelas abertas
old_poll = """        w->util_child = -1; w->util_child_kind = 0; dirty = 1;
    }
}"""
new_poll = """        w->util_child = -1; w->util_child_kind = 0; dirty = 1;
        /* Loop automatico desde o lancar pelo dock: Status e Processos
         * releem sozinhos a cada ~1 s, sem ENTER/F5 manual. */
        if (w->app == APP_STATUS)
            status_refresh(w);
        else if (w->app == APP_PROCS)
            procs_refresh(w);
    }
}"""
assert old_poll in data, "ancora util_poll nao encontrada"
data = data.replace(old_poll, new_poll, 1)

open(PATH, "wb").write(data.encode("utf-8"))
print("loop live + SMP/memoria aplicados; linhas:", data.count("\n"))
