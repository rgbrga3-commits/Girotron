#!/usr/bin/env python3
"""Anexa o lancador/executor da shell (parte B) ao fim do desktop.c."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
BLOCK = r'''
static int shell_launch_line(struct app_window *window, const char *line)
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
    /* Binario GUI conhecido ou qualquer executavel: filho directo,
     * como o dock (sem capturar saida). */
    if (shell_is_gui_binary(cmd) || shell_prog_exists(cmd)) {
        pid_t child = fork();
        if (child == 0) {
            if (args[0] != '\0')
                execlp(cmd, cmd, args, (char *)NULL);
            else
                execlp(cmd, cmd, (char *)NULL);
            _exit(127);
        }
        console_text_append_text(slot, "$ ");
        console_text_append_text(slot, line);
        console_text_append_text(slot, "\n[binario lancado na interface]\n");
        if (child > 0)
            snprintf(window->util_status, sizeof(window->util_status),
                "lancado: %s", cmd);
        dirty = 1;
        return 1;
    }
    /* Comando interno / texto: canal do console (saida interceptada). */
    snprintf(window->console_input, sizeof(window->console_input), "%s", cmd);
    window->console_input_length = strlen(window->console_input);
    snprintf(window->console_args, sizeof(window->console_args), "%s", args);
    window->console_args_length = strlen(window->console_args);
    window->console_line = 0;
    console_run(window, slot);
    dirty = 1;
    return 1;
}

static void shell_execute_line(struct app_window *window, const char *line)
{
    if (line == NULL || line[0] == '\0')
        return;
    shell_hist_push(window, line);
    (void)shell_launch_line(window, line);
}

static void shell_paste_and_run(struct app_window *window)
{
    FILE *file = fopen(CONSOLE_CLIPBOARD_PATH, "r");
    char line[CONSOLE_INPUT_MAX + 1];
    int n = 0;

    window->shell_queue_count = 0;
    if (file == NULL) {
        snprintf(window->util_status, sizeof(window->util_status),
            "clipboard vazio (Ctrl+V sem texto)");
        dirty = 1;
        return;
    }
    while (n < 8 && fgets(line, sizeof(line), file) != NULL) {
        size_t len = strlen(line);
        while (len > 0 && (line[len - 1] == '\n' || line[len - 1] == '\r'))
            line[--len] = '\0';
        if (line[0] == '\0')
            continue;
        snprintf(window->shell_queue[n], sizeof(window->shell_queue[0]),
            "%s", line);
        n++;
    }
    (void)fclose(file);
    window->shell_queue_count = n;
    snprintf(window->util_status, sizeof(window->util_status),
        n > 0 ? "a colar e executar %d linha(s)..." : "clipboard sem linhas",
        n);
    dirty = 1;
}

static void shell_poll_run(struct app_window *window)
{
    char line[CONSOLE_INPUT_MAX + 1];
    if (window->console_running || window->shell_queue_count <= 0)
        return;
    snprintf(line, sizeof(line), "%s", window->shell_queue[0]);
    if (window->shell_queue_count > 1)
        memmove(&window->shell_queue[0][0], &window->shell_queue[1][0],
            sizeof(window->shell_queue[0]) * (window->shell_queue_count - 1));
    window->shell_queue_count--;
    shell_execute_line(window, line);
}
'''
data = open(PATH, "rb").read().decode("utf-8", "replace")
if "shell_launch_line" in data:
    raise SystemExit("bloco B ja presente; abortar")
if not data.endswith("\n"):
    data += "\n"
open(PATH, "wb").write((data + BLOCK).encode("utf-8"))
print("shell parte B anexada; linhas:", (data + BLOCK).count("\n"))
