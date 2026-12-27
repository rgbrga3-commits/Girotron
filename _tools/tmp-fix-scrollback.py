#!/usr/bin/env python3
"""Scrollback infinito + buffer alternativo fullscreen (PTY em background)."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# 1) campos novos na janela (scrollback + alt buffer)
old_fields = """    int shell_pty_master;
    pid_t shell_pty_pid;
    int shell_pty_active;
};"""
new_fields = """    int shell_pty_master;
    pid_t shell_pty_pid;
    int shell_pty_active;
    /* Scrollback infinito: linhas completas ja' fechadas (editor que se
     * enche de cima para baixo). O grid visivel e' a ultima janela disto. */
    char shell_hist_lines[512][SHELL_COLS_MAX + 1];
    int shell_hist_line_count;
    /* Buffer alternativo (fullscreen byte-a-byte / sonda em background):
     * ESC[?1049h o activa; ESC[?1049l volta ao scrollback sem perder nada. */
    char shell_alt[SHELL_ROWS_MAX][SHELL_COLS_MAX + 1];
    int shell_alt_active;
    int shell_alt_cx;
    int shell_alt_cy;
};"""
assert old_fields in data, "campos pty nao encontrados"
data = data.replace(old_fields, new_fields, 1)

# 2) constants: declarar antes do struct (SHELL_COLS_MAX esta depois)
#    -> usar literais 96/28 directamente nos campos (ja' feito acima).
data = data.replace("char shell_hist_lines[512][SHELL_COLS_MAX + 1];",
                    "char shell_hist_lines[512][97];", 1)
data = data.replace("char shell_alt[SHELL_ROWS_MAX][SHELL_COLS_MAX + 1];",
                    "char shell_alt[28][97];", 1)

# 3) CSI: ?1049h/l alterna buffer (antes de tratar 'm'/'K'...)
old_csi = "static void shell_csi(struct app_window *window, char final)\n{"
assert old_csi in data, "shell_csi nao encontrada"
inject = old_csi + r"""
    /* Buffer alternativo fullscreen (programas interactivos): a sonda de
     * background continua a drenar o PTY; ao sair, o scrollback volta. */
    if (window->shell_nparams > 0 && window->shell_params[0] == 1049 &&
        final == 'h') {
        memset(window->shell_alt, ' ', sizeof(window->shell_alt));
        window->shell_alt_active = 1;
        window->shell_alt_cx = 0; window->shell_alt_cy = 0;
        return;
    }
    if (window->shell_nparams > 0 && window->shell_params[0] == 1049 &&
        final == 'l') {
        window->shell_alt_active = 0;
        return;
    }
"""
data = data.replace(old_csi, inject, 1)

open(PATH, "wb").write(data.encode("utf-8"))
print("scrollback+alt declarados; linhas:", data.count("\n"))
