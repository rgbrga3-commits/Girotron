#!/usr/bin/env python3
"""Anexa o canal PTY interactivo da shell ao fim do desktop.c."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
BLOCK = r'''
/* ---------------- Canal PTY interactivo (F2 na Shell) ----------------
 * Moldura classica do MINIX (a do telnetd/pty.c): o pai abre
 * /dev/ptypX (master), o filho faz setsid() e abre /dev/ttypX (escravo)
 * como stdin/stdout/stderr e corre /bin/sh. O desktop le o master sem
 * bloquear (O_NONBLOCK + drenagem curta por ciclo) e alimenta o grid;
 * cada tecla vai byte-a-byte para o master quando o PTY esta activo.
 * Sem PTY, a shell continua no canal do console (filho + ficheiro). */

static int shell_pty_start(struct app_window *window)
{
    char pty_name[32];
    char tty_name[32];
    int master = -1;
    int i;
    pid_t child;

    if (window->shell_pty_active)
        return 0;
    for (i = 0; i < 16; i++) {
        snprintf(pty_name, sizeof(pty_name), "/dev/ptyp%c",
            i < 10 ? '0' + i : 'a' + i - 10);
        master = open(pty_name, O_RDWR | O_NONBLOCK);
        if (master >= 0)
            break;
    }
    if (master < 0) {
        snprintf(window->util_status, sizeof(window->util_status),
            "PTY: sem /dev/ptyp* livre (%s)", strerror(errno));
        dirty = 1;
        return -1;
    }
    {
        size_t pl = strlen(pty_name);
        snprintf(tty_name, sizeof(tty_name), "/dev/ttyp%c",
            pl > 0 ? pty_name[pl - 1] : '0');
    }

    child = fork();
    if (child == 0) {
        int slave;
        (void)setsid();
        slave = open(tty_name, O_RDWR);
        if (slave < 0)
            _exit(127);
        (void)dup2(slave, 0);
        (void)dup2(slave, 1);
        (void)dup2(slave, 2);
        if (slave > 2)
            close(slave);
        close(master);
        execl("/bin/sh", "sh", (char *)NULL);
        _exit(127);
    }
    if (child < 0) {
        close(master);
        return -1;
    }
    window->shell_pty_master = master;
    window->shell_pty_pid = child;
    window->shell_pty_active = 1;
    window->shell_queue_count = 0;
    shell_feed(window, '\n');
    {
        const char *msg = "[PTY activo: sh interactivo byte-a-byte. "
                          "F2 desliga, ESC fecha a janela]\n";
        const char *p;
        for (p = msg; *p != '\0'; p++)
            shell_feed(window, *p);
    }
    snprintf(window->util_status, sizeof(window->util_status),
        "PTY activo (%s, shell pid %d)", tty_name, (int)child);
    dirty = 1;
    return 0;
}

static void shell_pty_stop(struct app_window *window)
{
    if (window->shell_pty_master >= 0) {
        close(window->shell_pty_master);
        window->shell_pty_master = -1;
    }
    if (window->shell_pty_pid > 0) {
        (void)kill(window->shell_pty_pid, SIGHUP);
        window->shell_pty_pid = -1;
    }
    window->shell_pty_active = 0;
    snprintf(window->util_status, sizeof(window->util_status),
        "PTY desligado (canal do console)");
    dirty = 1;
}

static void shell_pty_write(struct app_window *window, const char *bytes,
    size_t length)
{
    size_t done = 0;
    if (!window->shell_pty_active || window->shell_pty_master < 0)
        return;
    while (done < length) {
        ssize_t n = write(window->shell_pty_master, bytes + done,
            length - done);
        if (n <= 0)
            break;
        done += (size_t)n;
    }
}

static void shell_pty_poll(struct app_window *window)
{
    char buf[512];
    ssize_t n;
    size_t i;

    if (!window->shell_pty_active || window->shell_pty_master < 0)
        return;
    /* Drena sem bloquear: ate 4 leituras curtas por ciclo. */
    for (i = 0; i < 4; i++) {
        n = read(window->shell_pty_master, buf, sizeof(buf));
        if (n <= 0)
            break;
        {
            ssize_t j;
            for (j = 0; j < n; j++)
                shell_feed(window, buf[j]);
        }
        dirty = 1;
        if ((size_t)n < sizeof(buf))
            break;
    }
    /* Filho morto? (EOF do master tambem o denuncia.) */
    if (window->shell_pty_pid > 0) {
        int status;
        if (waitpid(window->shell_pty_pid, &status, WNOHANG) ==
            window->shell_pty_pid) {
            close(window->shell_pty_master);
            window->shell_pty_master = -1;
            window->shell_pty_pid = -1;
            window->shell_pty_active = 0;
            snprintf(window->util_status, sizeof(window->util_status),
                "PTY: shell terminou");
            dirty = 1;
        }
    }
}
'''
data = open(PATH, "rb").read().decode("utf-8", "replace")
if "shell_pty_start(struct app_window *window)\n{" in data:
    raise SystemExit("bloco ja presente; abortar")
if not data.endswith("\n"):
    data += "\n"
open(PATH, "wb").write((data + BLOCK).encode("utf-8"))
print("pty anexado; linhas:", (data + BLOCK).count("\n"))
