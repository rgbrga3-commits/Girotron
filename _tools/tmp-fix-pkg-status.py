#!/usr/bin/env python3
"""Install -> atalhos; Status/Procs via /proc (filho, a cada leitura)."""
import re

DESKTOP = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
PKG = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_pkg.c"

# --- 1) girotron_pkg.c: command_install grava atalho no ambiente ---
data = open(PKG, "rb").read().decode("utf-8", "replace")
old = '''    fprintf(out, "instalado %s em %s\\n", name, conf->prefix);
    return 0;'''
new = '''    fprintf(out, "instalado %s em %s\\n", name, conf->prefix);
    /* Atalho no ambiente de trabalho: aparece como icone com o nome final
     * e o clique lanca o programa (ver desktop). Fica em
     * <prefixo>/pkgin/atalhos/<nome>.origem para nao poluir /desktop. */
    {
        char adir[512], apath[512], exe[512], line[600];
        FILE *af;
        snprintf(adir, sizeof(adir), "%s/pkgin/atalhos", conf->prefix);
        (void)mkdir_tree(adir);
        snprintf(exe, sizeof(exe), "%s/bin/%s", conf->prefix, name);
        if (access(exe, X_OK) != 0)
            snprintf(exe, sizeof(exe), "%s/bin/%s", conf->prefix, entry->name);
        snprintf(apath, sizeof(apath), "%s/%s.origem", adir, name);
        af = fopen(apath, "w");
        if (af != NULL) {
            snprintf(line, sizeof(line), "/\\n%s\\n", exe);
            (void)fputs(line, af);
            (void)fclose(af);
            fprintf(out, "atalho no ambiente: %s (lanca %s)\\n", name, exe);
        }
    }
    return 0;'''
assert old in data, "ancora install nao encontrada"
data = data.replace(old, new, 1)
open(PKG, "wb").write(data.encode("utf-8"))
print("pkg.c: atalho no install anexado")

# --- 2) desktop.c: status_refresh via /proc (procfs a pedido) ---
d = open(DESKTOP, "rb").read().decode("utf-8", "replace")
s = d.rfind("static void status_refresh(struct app_window *window)")
e = d.find("\n}\n", s)
assert s >= 0 and e >= 0, "status_refresh nao encontrada"
new_status = r'''static void status_refresh(struct app_window *window)
{
    /* Leitura REAL via /proc + /dev, num filho (nunca no ciclo). O procfs
     * monta-se A PEDIDO com rslabel=procfs e o pci so' tem refresh (nunca
     * down/up -- mux.bd §3). Formato do anexo: barra + linhas detalhadas. */
    util_start_child(window, 1, UTIL_STATUS_PATH,
        "if [ ! -r /proc/meminfo ]; then "
        "/bin/service -c up /service/procfs >/dev/null 2>&1; "
        "mkdir -p /proc 2>/dev/null; "
        "mount -t procfs -o rslabel=procfs none /proc >/dev/null 2>&1 || "
        "mount -t procfs none /proc >/dev/null 2>&1; "
        "service refresh pci >/dev/null 2>&1; sleep 1; fi; "
        "ps=$(head -1 /proc/stat 2>/dev/null); "
        "mi=$(cat /proc/meminfo 2>/dev/null | head -1); "
        "np=$(ls /proc 2>/dev/null | grep -c '^[0-9]'); "
        "dfb=$(df -k / 2>/dev/null | tail -1 | awk '{print $4}'); "
        "net=OFF; test -c /dev/ip0 -o -c /dev/eth0 && net=ON; "
        "test -r /var/run/girotron-net.status && grep -q CONFIGURADO "
        "/var/run/girotron-net.status 2>/dev/null && net=ON; "
        "echo \"MEM: $mi\"; echo \"CPU: $ps\"; echo \"PROCS: $np\"; "
        "echo \"MEMBARRA: $mi | PROCS $np | DSK ${dfb}KB | NET:$net\"; "
        "echo -n 'DEV audio: '; test -c /dev/audio && echo OK || echo ausente; "
        "echo -n 'DEV kbdmux: '; test -c /dev/kbdmux && echo presente || echo ausente; "
        "echo -n 'DEV mousemux: '; test -c /dev/mousemux && echo presente || echo ausente; "
        "echo -n 'REDE: '; cat /var/run/girotron-net.status 2>/dev/null || echo ausente; "
        "echo -n 'SOM: '; cat /var/run/girotron-som.status 2>/dev/null || echo ausente; "
        "echo -n 'USB: '; cat /var/run/girotron-usb.status 2>/dev/null || echo ausente; "
        "echo \"DISCO: ${dfb}KB livres em /\"");
}
'''
d = d[:s] + new_status + d[e+2:]

# --- 3) desktop.c: procs_refresh via /proc (fallback ps) ---
s = d.rfind("static void procs_refresh(struct app_window *window)")
e = d.find("\n}\n", s)
assert s >= 0 and e >= 0, "procs_refresh nao encontrada"
new_procs = r'''static void procs_refresh(struct app_window *window)
{
    /* Lista REAL de /proc: pid + comando (comm) + estado (stat). O
     * `ps -o` do guest nem sempre aceita as opcoes -- por isso a fonte
     * primaria e' /proc/<pid>/comm, com ps como reserva. CPU/MEM por
     * processo nao existem em /proc no MINIX: mostram-se pid/estado/comando. */
    util_start_child(window, 2, UTIL_PROCS_PATH,
        "if [ ! -d /proc ]; then "
        "/bin/service -c up /service/procfs >/dev/null 2>&1; "
        "mkdir -p /proc 2>/dev/null; "
        "mount -t procfs -o rslabel=procfs none /proc >/dev/null 2>&1 || true; "
        "service refresh pci >/dev/null 2>&1; sleep 1; fi; "
        "echo 'PID ESTADO COMANDO'; "
        "for d in /proc/[0-9]*; do "
        "[ -d \"$d\" ] || continue; "
        "pid=${d#/proc/}; "
        "comm=$(cat $d/comm 2>/dev/null); "
        "st=$(cat $d/stat 2>/dev/null | awk '{print $3}'); "
        "[ -n \"$comm\" ] && echo \"$pid $st $comm\"; "
        "done | sort -n | head -60; "
        "ps -e 2>/dev/null | head -20");
}
'''
d = d[:s] + new_procs + d[e+2:]
open(DESKTOP, "wb").write(d.encode("utf-8"))
print("desktop: status/procs via /proc; linhas:", d.count("\n"))
