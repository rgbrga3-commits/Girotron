#!/usr/bin/env python3
"""Anexa a Shell colorida (parte B: CSI + feed) ao fim do desktop.c."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
BLOCK = r'''
static void shell_csi(struct app_window *window, char final)
{
    if (final == 'm') {
        shell_apply_sgr(window);
    } else if (final == 'K') {
        int c;
        for (c = window->shell_cx; c < window->shell_cols; c++) {
            window->shell_grid[window->shell_cy][c].ch = ' ';
            window->shell_grid[window->shell_cy][c].fg = window->shell_fg;
            window->shell_grid[window->shell_cy][c].bg = window->shell_bg;
        }
    } else if (final == 'J') {
        shell_clear(window);
    } else if (final == 'H' || final == 'f') {
        int row = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        int col = window->shell_nparams > 1 ? window->shell_params[1] : 1;
        if (row < 1) row = 1; if (col < 1) col = 1;
        window->shell_cy = row - 1; window->shell_cx = col - 1;
        if (window->shell_cy >= SHELL_ROWS_MAX)
            window->shell_cy = SHELL_ROWS_MAX - 1;
        if (window->shell_cx >= SHELL_COLS_MAX)
            window->shell_cx = SHELL_COLS_MAX - 1;
    } else if (final == 'A') {
        int n = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        window->shell_cy -= n; if (window->shell_cy < 0) window->shell_cy = 0;
    } else if (final == 'B') {
        int n = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        window->shell_cy += n;
        if (window->shell_cy >= SHELL_ROWS_MAX)
            window->shell_cy = SHELL_ROWS_MAX - 1;
    } else if (final == 'C') {
        int n = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        window->shell_cx += n;
        if (window->shell_cx >= SHELL_COLS_MAX)
            window->shell_cx = SHELL_COLS_MAX - 1;
    } else if (final == 'D') {
        int n = window->shell_nparams > 0 ? window->shell_params[0] : 1;
        window->shell_cx -= n; if (window->shell_cx < 0) window->shell_cx = 0;
    }
    window->shell_nparams = 0; window->shell_curparam = -1;
}

static void shell_feed(struct app_window *window, char c)
{
    if (window->shell_state == 1) {
        window->shell_state = (c == '[') ? 2 : 0;
        if (window->shell_state == 2) {
            window->shell_nparams = 0; window->shell_curparam = -1;
        }
        return;
    }
    if (window->shell_state == 2) {
        if (c >= '0' && c <= '9') {
            if (window->shell_curparam < 0) {
                if (window->shell_nparams < 8)
                    window->shell_params[window->shell_nparams++] = 0;
                window->shell_curparam =
                    window->shell_nparams > 0 ? window->shell_nparams - 1 : -1;
            }
            if (window->shell_curparam >= 0)
                window->shell_params[window->shell_curparam] =
                    window->shell_params[window->shell_curparam] * 10 + (c - '0');
            return;
        }
        if (c == ';') {
            window->shell_curparam = -1;
            if (window->shell_nparams < 8)
                window->shell_params[window->shell_nparams++] = 0;
            window->shell_curparam = window->shell_nparams - 1;
            return;
        }
        window->shell_state = 0;
        shell_csi(window, c);
        return;
    }
    if (c == '\033') { window->shell_state = 1; return; }
    if (c == '\r') { window->shell_cx = 0; return; }
    if (c == '\n') {
        window->shell_cx = 0; window->shell_cy++;
        if (window->shell_cy >= SHELL_ROWS_MAX) {
            shell_scroll_up(window);
            window->shell_cy = SHELL_ROWS_MAX - 1;
        }
        return;
    }
    if (c == '\b' || c == 127) {
        if (window->shell_cx > 0) {
            window->shell_cx--;
            window->shell_grid[window->shell_cy][window->shell_cx].ch = ' ';
        }
        return;
    }
    if (c >= 32 && c <= 126) {
        if (window->shell_cx >= SHELL_COLS_MAX) {
            window->shell_cx = 0; window->shell_cy++;
        }
        if (window->shell_cy >= SHELL_ROWS_MAX) {
            shell_scroll_up(window);
            window->shell_cy = SHELL_ROWS_MAX - 1;
        }
        window->shell_grid[window->shell_cy][window->shell_cx].ch = c;
        window->shell_grid[window->shell_cy][window->shell_cx].fg = window->shell_fg;
        window->shell_grid[window->shell_cy][window->shell_cx].bg = window->shell_bg;
        window->shell_cx++;
    }
}
'''
data = open(PATH, "rb").read().decode("utf-8", "replace")
if "static void shell_csi" in data:
    raise SystemExit("bloco B ja presente; abortar")
if not data.endswith("\n"):
    data += "\n"
open(PATH, "wb").write((data + BLOCK).encode("utf-8"))
print("shell parte B anexada; linhas:", (data + BLOCK).count("\n"))
