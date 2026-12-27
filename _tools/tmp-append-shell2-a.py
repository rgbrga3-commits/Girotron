#!/usr/bin/env python3
"""Anexa o lancador da shell (parte A) ao fim do desktop.c."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
BLOCK = r'''
/* ---------------- Editor de linha da Shell (sem caixa separada) -------
 * O prompt "$ " vive NO grid, na ultima linha livre. Cola (Ctrl+V) executa:
 * cada linha colada entra na fila e shell_poll_run() lanca-a quando o
 * comando anterior acabou. Binarios GUI sao lancados como o dock faz
 * (filho directo); o resto corre pelo canal do console e a saida e'
 * interceptada para o grid. */

static void shell_line_push_undo(struct app_window *window)
{
    snprintf(window->shell_undo, sizeof(window->shell_undo), "%s",
        window->shell_input);
    window->shell_has_undo = 1;
    window->shell_has_redo = 0;
}

static void shell_hist_push(struct app_window *window, const char *line)
{
    if (line[0] == '\0')
        return;
    if (window->shell_hist_count > 0 &&
        strcmp(window->shell_hist[window->shell_hist_count - 1], line) == 0)
        return;
    if (window->shell_hist_count >= 64) {
        memmove(&window->shell_hist[0][0], &window->shell_hist[1][0],
            sizeof(window->shell_hist[0]) * 63);
        window->shell_hist_count = 63;
    }
    snprintf(window->shell_hist[window->shell_hist_count],
        sizeof(window->shell_hist[0]), "%s", line);
    window->shell_hist_count++;
}

static void shell_line_set(struct app_window *window, const char *line)
{
    snprintf(window->shell_input, sizeof(window->shell_input), "%s", line);
    window->shell_input_length = strlen(window->shell_input);
    window->shell_cursor = (int)window->shell_input_length;
    window->shell_anchor = -1;
}

static int shell_is_gui_binary(const char *cmd)
{
    static const char *const guis[] = {
        "/usr/bin/player", "player",
        "/usr/bin/girotron_llm", "girotron_llm",
        "/usr/bin/girotron_player", "girotron_player",
        "eolita", "explorador", "girotron", NULL
    };
    int i;
    if (cmd == NULL || cmd[0] == '\0')
        return 0;
    for (i = 0; guis[i] != NULL; i++)
        if (strcmp(cmd, guis[i]) == 0)
            return 1;
    return 0;
}

static int shell_prog_exists(const char *prog)
{
    char path[256];
    struct stat st;
    const char *dirs[] = { "", "/usr/bin/", "/bin/", "/usr/pkg/bin/", NULL };
    int i;
    if (prog == NULL || prog[0] == '\0')
        return 0;
    if (strchr(prog, '/') != NULL)
        return stat(prog, &st) == 0 && (st.st_mode & 0111) != 0;
    for (i = 0; dirs[i] != NULL; i++) {
        snprintf(path, sizeof(path), "%s%s", dirs[i], prog);
        if (stat(path, &st) == 0 && (st.st_mode & 0111) != 0)
            return 1;
    }
    return 0;
}
'''
data = open(PATH, "rb").read().decode("utf-8", "replace")
if "shell_is_gui_binary" in data:
    raise SystemExit("bloco ja presente; abortar")
if not data.endswith("\n"):
    data += "\n"
open(PATH, "wb").write((data + BLOCK).encode("utf-8"))
print("editor shell parte A anexada; linhas:", (data + BLOCK).count("\n"))
