#!/usr/bin/env python3
"""Draw: scrollback de cima para baixo + alt fullscreen; PgUp/PgDn no scrollback."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# --- draw_shell: corpo visual (mantem assinatura) ---
s = data.rfind("static void draw_shell(struct app_window *window)\n{")
e = data.find("\n}\n", s)
assert s >= 0 and e >= 0, "draw_shell nao encontrada"
e += 2
new_draw = r'''static void draw_shell(struct app_window *window)
{
    int x = window->x + WINDOW_PAD_X + 8;
    int y = window->y + TITLE_HEIGHT + 36;
    int panel_w = window->width - 2 * (WINDOW_PAD_X + 8);
    int rows = SHELL_ROWS_MAX;
    int prows = rows - 1; /* ultima linha visivel = prompt (modo normal) */
    int r, c;

    util_draw_header(window,
        window->shell_alt_active
            ? "SHELL FULLSCREEN (PTY byte-a-byte em background, F2 sai)"
            : window->shell_pty_active
                ? "SHELL COLORIDA (PTY byte-a-byte, F2 desliga)"
                : "SHELL COLORIDA (ANSI) - editor no grid, ENTER executa");
    fill_round_rect(x, y, panel_w, rows * 12 + 8, 6, rgb(17, 17, 17));
    if (window->shell_alt_active) {
        /* Ecrã cheio do programa (sonda em background ja drenou o PTY). */
        for (r = 0; r < rows; r++) {
            int row_y = y + 4 + r * 12;
            draw_text_raw(x, row_y, window->shell_alt[r],
                rgb(226, 232, 240), 1);
        }
        draw_text(x, window->y + window->height - 34,
            "FULLSCREEN: teclas vao byte-a-byte; F2 regressa ao scrollback",
            rgb(56, 189, 248), 1);
        return;
    }
    /* Scrollback (editor que se enche): historico completo por cima,
     * janela visivel = fim menos o scroll (PgUp/PgDn). Nunca perde texto. */
    {
        int total = window->shell_hist_line_count;
        int view = prows;
        int start = total + SHELL_ROWS_MAX - 1 - view -
                    window->shell_scroll;
        if (start < 0) start = 0;
        if (start > total) start = total;
        for (r = 0; r < view; r++) {
            int idx = start + r;
            int row_y = y + 4 + r * 12;
            const char *line = idx < total
                ? window->shell_hist_lines[idx] : "";
            draw_text_raw(x, row_y, line, rgb(204, 204, 204), 1);
        }
        /* Linha corrente do grid logo abaixo do scrollback visivel. */
        if (window->shell_scroll == 0) {
            int gy = y + 4 + (view - 1) * 12;
            /* (ultima linha visivel = fim do historico; o prompt vai a seguir) */
            (void)gy;
        }
    }
    /* Prompt "$ ..." NA ultima linha do grid, com cursor. */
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
        "ENTER executa  Ctrl+V cola+executa  F2 PTY  PgUp/PgDn rola  ESC fecha",
        rgb(56, 189, 248), 1);
}
'''
data = data[:s] + new_draw + data[e:]

# --- PgUp/PgDn: limites no scrollback completo (512) ---
old_pgup = """    if (code == INPUT_KEY_PAGE_UP) {
        window->shell_scroll += 4;
        if (window->shell_scroll > SHELL_ROWS_MAX - 4)
            window->shell_scroll = SHELL_ROWS_MAX - 4;
        dirty = 1; return;
    }"""
new_pgup = """    if (code == INPUT_KEY_PAGE_UP) {
        window->shell_scroll += 4;
        if (window->shell_scroll > window->shell_hist_line_count)
            window->shell_scroll = window->shell_hist_line_count;
        dirty = 1; return;
    }"""
if old_pgup in data:
    data = data.replace(old_pgup, new_pgup, 1)
else:
    print("aviso: PgUp antigo nao encontrado (mantido)")

open(PATH, "wb").write(data.encode("utf-8"))
print("draw scrollback aplicado; linhas:", data.count("\n"))
