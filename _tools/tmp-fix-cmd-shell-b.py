#!/usr/bin/env python3
"""Shell cmd (parte B): shell_launch_line com start/run/shell."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")
s = data.rfind("static int shell_launch_line(")
e = data.find("\n}\n", s)
assert s >= 0 and e >= 0, "shell_launch_line nao encontrada"
e += 2
new = r'''static int shell_launch_line(struct app_window *window, const char *line)
{
    char cmd[CONSOLE_INPUT_MAX + 1];
    char args[CONSOLE_INPUT_MAX + 1];
    char *sp;
    int slot = (int)(window - windows);

    snprintf(cmd, sizeof(cmd), "%s", line);
    sp = strchr(cmd, ' ');
    if (sp != NULL) {
        *sp = '\0';
        snprintf(args, sizeof(args), "%s", sp + 1);
        while (args[0] == ' ') memmove(args, args + 1, strlen(args));
    } else {
        args[0] = '\0';
    }
    /* start/run/shell <prog> [params]: lanca como o dock (filho directo). */
    if (strcmp(cmd, "start") == 0 || strcmp(cmd, "run") == 0 ||
        strcmp(cmd, "shell") == 0) {
        char prog[CONSOLE_INPUT_MAX + 1];
        char pargs[CONSOLE_INPUT_MAX + 1];
        char *sp2;
        if (args[0] == '\0') {
            console_text_append_text(slot,
                "uso: start <programa> [parametros]\n");
            return 0;
        }
        snprintf(prog, sizeof(prog), "%s", args);
        sp2 = strchr(prog, ' ');
        if (sp2 != NULL) {
            *sp2 = '\0';
            snprintf(pargs, sizeof(pargs), "%s", sp2 + 1);
            while (pargs[0] == ' ') memmove(pargs, pargs + 1, strlen(pargs));
        } else {
            pargs[0] = '\0';
        }
        if (!shell_prog_exists(prog)) {
            console_text_append_text(slot, "nao conheco o comando: ");
            console_text_append_text(slot, prog);
            console_text_append_text(slot, "\n");
            return 0;
        }
        {
            pid_t child = fork();
            if (child == 0) {
                if (pargs[0] != '\0')
                    execlp(prog, prog, pargs, (char *)NULL);
                else
                    execlp(prog, prog, (char *)NULL);
                _exit(127);
            }
            if (child > 0) {
                char note[CONSOLE_INPUT_MAX + 64];
                snprintf(note, sizeof(note),
                    "[start %s pid %d%s]\n", prog, (int)child,
                    pargs[0] != '\0' ? " (a correr)" : "");
                console_text_append_text(slot, note);
                snprintf(window->util_status, sizeof(window->util_status),
                    "lancado: %s (pid %d)", prog, (int)child);
            }
            dirty = 1;
            return 1;
        }
    }
    /* pkgin/pkgsrc e comandos MINIX conhecidos: canal capturado. */
    {
        static const char *const known[] = {
            "ls", "cat", "ps", "dir", "sh", "echo", "kill", "df",
            "netstat", "ping", "sonda", "inet", "rede", "pkgin",
            "girotron_pkgin", "date", "id", "whoami", "hostname",
            "pwd", "cd", "mkdir", "rmdir", "rm", "cp", "mv", "grep",
            "head", "tail", "wc", "sleep", "uname", "mount", "umount",
            "reboot", "poweroff", "halt", "sync", NULL
        };
        int i, found = 0;
        if (shell_is_gui_binary(cmd) && !shell_prog_exists(cmd))
            found = 0;
        else if (shell_prog_exists(cmd) ||
                 strncmp(cmd, "pkg_", 4) == 0 ||
                 strncmp(cmd, "pkgin_", 6) == 0)
            found = 1;
        for (i = 0; known[i] != NULL && !found; i++)
            if (strcmp(cmd, known[i]) == 0)
                found = 1;
        if (!found) {
            console_text_append_text(slot, "nao conheco o comando: ");
            console_text_append_text(slot, cmd);
            console_text_append_text(slot,
                "\n(use start/run/shell <programa> [params] para binarios)\n");
            dirty = 1;
            return 0;
        }
    }
    snprintf(window->console_input, sizeof(window->console_input), "%s", cmd);
    window->console_input_length = strlen(window->console_input);
    snprintf(window->console_args, sizeof(window->console_args), "%s", args);
    window->console_args_length = strlen(window->console_args);
    window->console_line = 0;
    console_run(window, slot);
    dirty = 1;
    return 1;
}
'''
data = data[:s] + new + data[e:]
open(PATH, "wb").write(data.encode("utf-8"))
print("shell_launch_line cmd aplicada; linhas:", data.count("\n"))
