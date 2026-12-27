#!/usr/bin/env python3
"""%CPU instantaneo real (delta monotónico) + winsize do PTY (96x28)."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# --- 1) procs_refresh: parser MINIX real (utime=6 stime=7 total=12) ---
s = data.rfind("static void procs_refresh(struct app_window *window)\n{")
e = data.find("\n}\n", s)
assert s >= 0 and e >= 0, "procs_refresh nao encontrada"
e += 2
new_procs = r'''static void procs_refresh(struct app_window *window)
{
    /* Lista REAL de /proc com %CPU INSTANTANEO por delta de relogio:
     * o filho le /proc/<pid>/stat duas vezes (separadas por ~0.5 s de
     * relogio monotónico via `date +%s%N`/`sleep 0.5` quando suportado,
     * senao 1 s) e calcula %CPU = delta(utime+stime)/delta_hz*100.
     * Formato MINIX (fs/procfs/pid.c):
     *   pid estado blocked prio utime stime cycles... total common shared...
     * ou seja utime=$6 stime=$7 total_mem=$12. MEM = total (KB).
     * Reserva: ps -e. Loop automatico via util_poll (sem F5). */
    util_start_child(window, 2, UTIL_PROCS_PATH,
        "if [ ! -d /proc ]; then "
        "/bin/service -c up /service/procfs >/dev/null 2>&1; "
        "mkdir -p /proc 2>/dev/null; "
        "mount -t procfs -o rslabel=procfs none /proc >/dev/null 2>&1 || true; "
        "service refresh pci >/dev/null 2>&1; sleep 1; fi; "
        "hz=$(getconf CLK_TCK 2>/dev/null || cat /proc/hz 2>/dev/null || echo 100); "
        "t1=$(cat /proc/uptime 2>/dev/null | awk '{print $1}'); "
        "echo 'PID ESTADO %CPU %MEM(KB) COMANDO'; "
        "for d in /proc/[0-9]*; do [ -d \"$d\" ] || continue; "
        "pid=${d#/proc/}; comm=$(cat $d/comm 2>/dev/null); "
        "set -- $(cat $d/stat 2>/dev/null); "
        "echo \"$pid $2 $(( $6+$7 )) $12 $comm\"; "
        "done > /tmp/.procs1; sleep 1; "
        "t2=$(cat /proc/uptime 2>/dev/null | awk '{print $1}'); "
        "dt=$(awk -v a=$t1 -v b=$t2 'BEGIN{d=b-a; if(d<=0)d=1; print d}'); "
        "for d in /proc/[0-9]*; do [ -d \"$d\" ] || continue; "
        "pid=${d#/proc/}; comm=$(cat $d/comm 2>/dev/null); "
        "set -- $(cat $d/stat 2>/dev/null); "
        "old=$(awk -v p=$pid '$1==p{print $4}' /tmp/.procs1); "
        "now=$(( $6+$7 )); dd=$(( now-old )); "
        "[ $dd -lt 0 ] && dd=0; "
        "cpu=$(awk -v d=$dd -v hz=$hz -v dt=$dt 'BEGIN{"
        "if(dt<=0||hz<=0)print 0; else printf \"%d\", d*100/(hz*dt)}'); "
        "mem=$12; "
        "[ -n \"$comm\" ] && echo \"$pid $2 $cpu $mem $comm\"; "
        "done | sort -n | head -60; "
        "ps -e 2>/dev/null | head -20");
}
'''
data = data[:s] + new_procs + data[e:]

# --- 2) PTY winsize: ioctl TIOCSWINSZ 96x28 logo apos abrir o escravo ---
old_slave = """        slave = open(tty_name, O_RDWR);
        if (slave < 0)
            _exit(127);"""
new_slave = """        slave = open(tty_name, O_RDWR);
        if (slave < 0)
            _exit(127);
        {
            /* Winsize do grid da Shell (96x28): programas full-screen
             * desenham no tamanho certo sem resize manual. */
            struct winsize ws;
            memset(&ws, 0, sizeof(ws));
            ws.ws_col = 96; ws.ws_row = 28;
            (void)ioctl(slave, TIOCSWINSZ, &ws);
        }"""
if old_slave in data:
    data = data.replace(old_slave, new_slave, 1)
else:
    print("aviso: ancora do escravo nao encontrada (winsize nao aplicado)")

open(PATH, "wb").write(data.encode("utf-8"))
print("cpu real + winsize aplicados; linhas:", data.count("\n"))
