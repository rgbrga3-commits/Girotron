#!/usr/bin/env python3
"""Anexa a Shell colorida (parte A: grid + SGR) ao fim do desktop.c."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
BLOCK = r'''
/* ---------------- Shell colorida (letra 'S', sub-menu) ----------------
 * Grid de celulas com cor por cima do canal do Terminal: sem PTY, sem tty,
 * sem tcsetattr -- o desktop ja tem o teclado nao-bloqueante e o console ja
 * corre comandos em filho para um ficheiro. Aqui so se pinta o ANSI
 * (ESC [ ...) desse mesmo texto. Linha UNICA "comando params..."
 * (ex.: dir c:\): os parametros vao na mesma linha e chegam ao programa
 * como argv via console_run(). */

#define SHELL_COLS_MAX 96
#define SHELL_ROWS_MAX 28
#define SHELL_FG_DEFAULT 0x00CCCCCCu
#define SHELL_BG_DEFAULT 0x00111111u

static const uint32_t shell_palette[16] = {
    0x00000000u, 0x00AA0000u, 0x0000AA00u, 0x00AA5500u,
    0x000000AAu, 0x00AA00AAu, 0x00AAAAAAu, 0x00AAAAAAu,
    0x00555555u, 0x00FF5555u, 0x0055FF55u, 0x00FFFF55u,
    0x005555FFu, 0x00FF55FFu, 0x0055FFFFu, 0x00FFFFFFu
};
static size_t shell_seen[MAX_WINDOWS];
static void shell_feed(struct app_window *window, char c);

static void shell_clear(struct app_window *window)
{
    int r, c;
    window->shell_cols = SHELL_COLS_MAX;
    window->shell_rows = SHELL_ROWS_MAX;
    window->shell_cx = 0; window->shell_cy = 0;
    window->shell_fg = SHELL_FG_DEFAULT; window->shell_bg = SHELL_BG_DEFAULT;
    window->shell_scroll = 0; window->shell_state = 0;
    window->shell_nparams = 0; window->shell_curparam = -1;
    for (r = 0; r < SHELL_ROWS_MAX; r++)
        for (c = 0; c < SHELL_COLS_MAX; c++) {
            window->shell_grid[r][c].ch = ' ';
            window->shell_grid[r][c].fg = window->shell_fg;
            window->shell_grid[r][c].bg = window->shell_bg;
        }
}

static void shell_reset(struct app_window *window)
{
    int slot = (int)(window - windows);
    const char *text = console_text[slot];
    size_t len = console_text_length[slot];
    size_t i;
    shell_clear(window);
    window->shell_input[0] = '\0';
    window->shell_input_length = 0;
    for (i = 0; i < len; i++)
        shell_feed(window, text[i]);
    shell_seen[slot] = len;
}

static void shell_scroll_up(struct app_window *window)
{
    int r, c;
    memmove(&window->shell_grid[0][0], &window->shell_grid[1][0],
        sizeof(window->shell_grid[0]) * (SHELL_ROWS_MAX - 1));
    r = SHELL_ROWS_MAX - 1;
    for (c = 0; c < SHELL_COLS_MAX; c++) {
        window->shell_grid[r][c].ch = ' ';
        window->shell_grid[r][c].fg = window->shell_fg;
        window->shell_grid[r][c].bg = window->shell_bg;
    }
}

static void shell_apply_sgr(struct app_window *window)
{
    int i;
    if (window->shell_nparams == 0) {
        window->shell_fg = SHELL_FG_DEFAULT;
        window->shell_bg = SHELL_BG_DEFAULT;
        return;
    }
    for (i = 0; i < window->shell_nparams; i++) {
        int p = window->shell_params[i];
        if (p == 0) { window->shell_fg = SHELL_FG_DEFAULT;
                      window->shell_bg = SHELL_BG_DEFAULT; }
        else if (p >= 30 && p <= 37) window->shell_fg = shell_palette[p - 30];
        else if (p >= 90 && p <= 97) window->shell_fg = shell_palette[p - 90 + 8];
        else if (p >= 40 && p <= 47) window->shell_bg = shell_palette[p - 40];
        else if (p >= 100 && p <= 107) window->shell_bg = shell_palette[p - 100 + 8];
        else if (p == 39) window->shell_fg = SHELL_FG_DEFAULT;
        else if (p == 49) window->shell_bg = SHELL_BG_DEFAULT;
    }
}
'''
data = open(PATH, "rb").read().decode("utf-8", "replace")
if "Shell colorida (letra 'S'" in data:
    raise SystemExit("bloco ja presente; abortar")
if not data.endswith("\n"):
    data += "\n"
open(PATH, "wb").write((data + BLOCK).encode("utf-8"))
print("shell parte A anexada; linhas:", (data + BLOCK).count("\n"))
