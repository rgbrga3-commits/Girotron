#!/usr/bin/env python3
"""Anexa a Shell colorida (parte C: run/poll/draw/key) ao fim do desktop.c."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
BLOCK = r'''
/* Linha UNICA "comando params...": parte no primeiro espaco e entrega ao
 * console_run existente (que ja passa os parametros como argv). */
static void shell_run(struct app_window *window)
{
    int slot = (int)(window - windows);
    char *line = window->shell_input;
    char *sp;

    while (window->shell_input_length > 0 &&
           line[window->shell_input_length - 1] == ' ')
        line[--window->shell_input_length] = '\0';
    if (window->shell_input_length == 0)
        return;
    sp = strchr(line, ' ');
    if (sp != NULL) {
        *sp = '\0';
        while (sp[1] == ' ') sp++;
        snprintf(window->console_args,
            sizeof(window->console_args), "%s", sp + 1);
        window->console_args_length = strlen(window->console_args);
    } else {
        window->console_args[0] = '\0';
        window->console_args_length = 0;
    }
    snprintf(window->console_input, sizeof(window->console_input), "%s", line);
    window->console_input_length = strlen(window->console_input);
    window->console_line = 0;
    console_run(window, slot); /* ja ecoa "$ comando params" no historico */
    window->shell_input[0] = '\0';
    window->shell_input_length = 0;
    window->shell_scroll = 0;
    dirty = 1;
}

static void shell_poll(void)
{
    int i;
    for (i = 0; i < MAX_WINDOWS; i++) {
        struct app_window *w = &windows[i];
        const char *text;
        size_t len, j;
        if (!w->open || w->app != APP_SHELL) continue;
        text = console_text[i];
        len = console_text_length[i];
        if (len < shell_seen[i]) shell_seen[i] = 0;
        for (j = shell_seen[i]; j < len; j++)
            shell_feed(w, text[j]);
        if (len != shell_seen[i]) {
            shell_seen[i] = len;
            dirty = 1;
        }
    }
}

static void draw_shell(struct app_window *window)
{
    int x = window->x + WINDOW_PAD_X + 8;
    int y = window->y + TITLE_HEIGHT + 36;
    int panel_w = window->width - 2 * (WINDOW_PAD_X + 8);
    int rows = SHELL_ROWS_MAX;
    int r, c;

    util_draw_header(window, "SHELL COLORIDA (ANSI) - linha unica: dir c:\\");
    fill_round_rect(x, y, panel_w, rows * 12 + 8, 6, rgb(17, 17, 17));
    for (r = 0; r < rows; r++) {
        int row_y = y + 4 + r * 12;
        int top = r + window->shell_scroll;
        if (top < 0 || top >= SHELL_ROWS_MAX) continue;
        for (c = 0; c < SHELL_COLS_MAX; c++) {
            char one[2];
            uint32_t fg = window->shell_grid[top][c].fg;
            uint32_t bg = window->shell_grid[top][c].bg;
            if (bg != SHELL_BG_DEFAULT)
                fill_rect(x + c * 6, row_y, 6, 8, bg);
            one[0] = window->shell_grid[top][c].ch;
            one[1] = '\0';
            if (one[0] != ' ')
                draw_text_raw(x + c * 6, row_y, one, fg, 1);
        }
    }
    /* Prompt: UMA linha "comando params..." (borda verde-amarela). */
    {
        int py = y + rows * 12 + 14;
        fill_round_rect(x, py - 2, panel_w, 18, 4, rgb(154, 205, 50));
        fill_round_rect(x + 2, py, panel_w - 4, 14, 3, rgb(17, 17, 17));
        draw_text_raw(x + 6, py + 2, ">", rgb(154, 205, 50), 1);
        draw_text_raw(x + 14, py + 2, window->shell_input,
            window->console_running ? rgb(148, 163, 184) : rgb(226, 232, 240), 1);
        if (window->console_running)
            draw_text_raw(x + panel_w - 90, py + 2, "...a correr",
                rgb(251, 191, 36), 1);
    }
    draw_text(x, window->y + window->height - 34,
        "ENTER executa  PGUP/PGDN rola  ESC fecha  (params na mesma linha)",
        rgb(56, 189, 248), 1);
}

static void shell_key(struct app_window *window,
    const struct input_event *event)
{
    char ch = 0;
    if (event->value != INPUT_PRESS) return;
    if (event->code == INPUT_KEY_ESCAPE) { util_close_window(window); return; }
    if (event->code == INPUT_KEY_ENTER) { shell_run(window); return; }
    if (event->code == INPUT_KEY_PAGE_UP) {
        window->shell_scroll += 4;
        if (window->shell_scroll > SHELL_ROWS_MAX - 4)
            window->shell_scroll = SHELL_ROWS_MAX - 4;
        dirty = 1; return;
    }
    if (event->code == INPUT_KEY_PAGE_DOWN) {
        window->shell_scroll -= 4;
        if (window->shell_scroll < 0) window->shell_scroll = 0;
        dirty = 1; return;
    }
    if (event->code == INPUT_KEY_BACKSPACE) {
        if (window->shell_input_length > 0)
            window->shell_input[--window->shell_input_length] = '\0';
        dirty = 1; return;
    }
    ch = llm_event_char(event);
    if (ch == 0) return;
    if (window->shell_input_length < CONSOLE_INPUT_MAX) {
        window->shell_input[window->shell_input_length++] = ch;
        window->shell_input[window->shell_input_length] = '\0';
        dirty = 1;
    }
}
'''
data = open(PATH, "rb").read().decode("utf-8", "replace")
if "static void shell_run" in data:
    raise SystemExit("bloco C ja presente; abortar")
if not data.endswith("\n"):
    data += "\n"
open(PATH, "wb").write((data + BLOCK).encode("utf-8"))
print("shell parte C anexada; linhas:", (data + BLOCK).count("\n"))
