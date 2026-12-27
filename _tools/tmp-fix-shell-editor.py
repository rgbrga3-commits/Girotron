#!/usr/bin/env python3
"""Substitui shell_run/draw_shell/shell_key pelo editor integrado no grid."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

def find_fn(name):
    marker = "static void %s(" % name
    i = data.rfind(marker)
    if i < 0:
        raise SystemExit("%s nao encontrada" % name)
    return i

# --- shell_run: nova versao (classifica e lanca) ---
s = find_fn("shell_run")
e = data.find("\n}\n", s)
if e < 0:
    raise SystemExit("fim shell_run nao encontrado")
e += 2
new_run = r'''static void shell_run(struct app_window *window)
{
    char line[CONSOLE_INPUT_MAX + 1];
    while (window->shell_input_length > 0 &&
           window->shell_input[window->shell_input_length - 1] == ' ')
        window->shell_input[--window->shell_input_length] = '\0';
    if (window->shell_input_length == 0)
        return;
    snprintf(line, sizeof(line), "%s", window->shell_input);
    /* historico + desfazer guardado antes de limpar */
    shell_hist_push(window, line);
    shell_line_push_undo(window);
    shell_execute_line(window, line);
    window->shell_input[0] = '\0';
    window->shell_input_length = 0;
    window->shell_cursor = 0;
    window->shell_anchor = -1;
    window->shell_hist_idx = -1;
    window->shell_saved_valid = 0;
    window->shell_scroll = 0;
    dirty = 1;
}
'''
data = data[:s] + new_run + data[e:]

# --- draw_shell: prompt no grid, sem caixa separada ---
s = find_fn("draw_shell")
e = data.find("\n}\n", s)
if e < 0:
    raise SystemExit("fim draw_shell nao encontrado")
e += 2
new_draw = r'''static void draw_shell(struct app_window *window)
{
    int x = window->x + WINDOW_PAD_X + 8;
    int y = window->y + TITLE_HEIGHT + 36;
    int panel_w = window->width - 2 * (WINDOW_PAD_X + 8);
    int rows = SHELL_ROWS_MAX;
    int prows = rows - 1; /* ultima linha = prompt "$ ..." */
    int r, c;

    util_draw_header(window, "SHELL COLORIDA (ANSI) - editor de linha no grid");
    fill_round_rect(x, y, panel_w, rows * 12 + 8, 6, rgb(17, 17, 17));
    for (r = 0; r < prows; r++) {
        int row_y = y + 4 + r * 12;
        int top = r + window->shell_scroll;
        if (top < 0 || top >= SHELL_ROWS_MAX) continue;
        for (c = 0; c < SHELL_COLS_MAX; c++) {
            char one[2];
            uint32_t fg = window->shell_grid[top][c].fg;
            uint32_t bg = window->shell_grid[top][c].bg;
            int sel = window->shell_anchor >= 0 &&
                ((c >= window->shell_anchor && c < window->shell_cursor) ||
                 (c >= window->shell_cursor && c < window->shell_anchor));
            if (sel) bg = rgb(30, 64, 175);
            if (bg != SHELL_BG_DEFAULT)
                fill_rect(x + c * 6, row_y, 6, 8, bg);
            one[0] = window->shell_grid[top][c].ch;
            one[1] = '\0';
            if (one[0] != ' ')
                draw_text_raw(x + c * 6, row_y, one, fg, 1);
        }
    }
    /* Prompt "$ ..." NA ultima linha do grid (sem caixa fora do editor). */
    {
        int py = y + 4 + prows * 12;
        int i;
        draw_text_raw(x, py, "$", rgb(154, 205, 50), 1);
        draw_text_raw(x + 8, py, " ", rgb(226, 232, 240), 1);
        for (i = 0; window->shell_input[i] != '\0' && i < SHELL_COLS_MAX - 4; i++) {
            char one[2];
            int sel = window->shell_anchor >= 0 &&
                ((i >= window->shell_anchor && i < window->shell_cursor) ||
                 (i >= window->shell_cursor && i < window->shell_anchor));
            one[0] = window->shell_input[i]; one[1] = '\0';
            if (sel) fill_rect(x + 12 + i * 6, py, 6, 8, rgb(30, 64, 175));
            draw_text_raw(x + 12 + i * 6, py, one,
                window->console_running ? rgb(148, 163, 184)
                                        : rgb(226, 232, 240), 1);
        }
        /* cursor: bloco verde-amarelo na posicao */
        fill_rect(x + 12 + window->shell_cursor * 6, py, 2, 8,
            rgb(154, 205, 50));
        if (window->console_running)
            draw_text_raw(x + panel_w - 90, py, "...a correr",
                rgb(251, 191, 36), 1);
        if (window->shell_searching) {
            char buf[160];
            snprintf(buf, sizeof(buf), "[busca: %s]", window->shell_search);
            draw_text_raw(x + 12 + window->shell_input_length * 6 + 12, py,
                buf, rgb(251, 191, 36), 1);
        }
    }
    draw_text(x, window->y + window->height - 34,
        "ENTER executa  Ctrl+V cola+executa  Ctrl+R busca  PgUp/PgDn rola  ESC fecha",
        rgb(56, 189, 248), 1);
}
'''
data = data[:s] + new_draw + data[e:]

open(PATH, "wb").write(data.encode("utf-8"))
print("shell_run + draw_shell substituidos; linhas:", data.count("\n"))
