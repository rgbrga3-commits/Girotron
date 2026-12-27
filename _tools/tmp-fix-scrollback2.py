#!/usr/bin/env python3
"""Feed para scrollback/alt + draw com scrollback (parte 2)."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# --- declarações antecipadas ---
old_decl = "static void shell_hist_push(struct app_window *window, const char *line);"
assert old_decl in data
data = data.replace(old_decl, old_decl + "\nstatic void shell_commit_line(struct app_window *window);", 1)

# --- shell_commit_line + feed alternativo: inserir antes de shell_feed ---
anchor = "static void shell_feed(struct app_window *window, char c)\n{"
i = data.rfind(anchor)
assert i >= 0, "shell_feed nao encontrada"
helpers = r'''/* Fecha a linha corrente do grid no scrollback infinito (a 1a linha fica
 * no topo; as novas caem sempre por baixo das antigas). */
static void shell_commit_line(struct app_window *window)
{
    char line[97];
    int c;
    for (c = 0; c < 96; c++)
        line[c] = window->shell_grid[0][c].ch;
    line[96] = '\0';
    /* apara espacos a direita */
    {
        int e = 95;
        while (e >= 0 && line[e] == ' ') line[e--] = '\0';
    }
    if (window->shell_hist_line_count >= 512) {
        memmove(&window->shell_hist_lines[0][0],
            &window->shell_hist_lines[1][0],
            sizeof(window->shell_hist_lines[0]) * 511);
        window->shell_hist_line_count = 511;
    }
    snprintf(window->shell_hist_lines[window->shell_hist_line_count],
        sizeof(window->shell_hist_lines[0]), "%s", line);
    window->shell_hist_line_count++;
}

static void shell_feed_alt(struct app_window *window, char c)
{
    if (c == '\r') { window->shell_alt_cx = 0; return; }
    if (c == '\n') {
        window->shell_alt_cx = 0; window->shell_alt_cy++;
        if (window->shell_alt_cy >= 28) {
            memmove(&window->shell_alt[0][0], &window->shell_alt[1][0],
                sizeof(window->shell_alt[0]) * 27);
            memset(window->shell_alt[27], ' ', sizeof(window->shell_alt[27]));
            window->shell_alt_cy = 27;
        }
        return;
    }
    if (c == '\b' || c == 127) {
        if (window->shell_alt_cx > 0) window->shell_alt_cx--;
        return;
    }
    if (c >= 32 && c <= 126) {
        if (window->shell_alt_cx >= 96) {
            window->shell_alt_cx = 0; window->shell_alt_cy++;
            if (window->shell_alt_cy >= 28)
                window->shell_alt_cy = 27;
        }
        window->shell_alt[window->shell_alt_cy][window->shell_alt_cx] = c;
        window->shell_alt_cx++;
    }
}

'''
data = data[:i] + helpers + data[i:]

# --- shell_feed: roteia para o alt quando activo; '\n' comita no scrollback ---
old_nl = """    if (c == '\\n') {
        window->shell_cx = 0; window->shell_cy++;
        if (window->shell_cy >= SHELL_ROWS_MAX) {
            shell_scroll_up(window);
            window->shell_cy = SHELL_ROWS_MAX - 1;
        }
        return;
    }"""
new_nl = """    if (window->shell_alt_active) { shell_feed_alt(window, c); return; }
    if (c == '\\n') {
        window->shell_cx = 0; window->shell_cy++;
        if (window->shell_cy >= SHELL_ROWS_MAX) {
            shell_commit_line(window);
            shell_scroll_up(window);
            window->shell_cy = SHELL_ROWS_MAX - 1;
        }
        return;
    }"""
assert old_nl in data, "bloco \\n nao encontrado"
data = data.replace(old_nl, new_nl, 1)

open(PATH, "wb").write(data.encode("utf-8"))
print("scrollback feed aplicado; linhas:", data.count("\n"))
