#!/usr/bin/env python3
"""Insere os atalhos Ctrl no inicio de shell_key (antes do ENTER simples)."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")
anchor = "    if (event->code == INPUT_KEY_ENTER) { shell_run(window); return; }"
i = data.rfind(anchor)
if i < 0:
    raise SystemExit("ancora ENTER nao encontrada")
insert = r'''    if (ctrl_down && code == INPUT_KEY_V) { shell_paste_and_run(window); return; }
    if (ctrl_down && code == INPUT_KEY_C) {
        if (window->shell_anchor >= 0) {
            int fd = open(CONSOLE_CLIPBOARD_PATH, O_WRONLY | O_CREAT | O_TRUNC, 0644);
            if (fd >= 0) {
                int a = window->shell_anchor < window->shell_cursor
                    ? window->shell_anchor : window->shell_cursor;
                int b = window->shell_anchor < window->shell_cursor
                    ? window->shell_cursor : window->shell_anchor;
                (void)write(fd, window->shell_input + a, (size_t)(b - a));
                close(fd);
            }
            window->shell_anchor = -1; dirty = 1;
        } else if (window->console_running && window->console_pid > 0) {
            (void)kill(window->console_pid, SIGINT);
            snprintf(window->util_status, sizeof(window->util_status),
                "SIGINT enviado ao comando (pid %d)", (int)window->console_pid);
            dirty = 1;
        }
        return;
    }
    if (ctrl_down && code == INPUT_KEY_L) {
        shell_clear(window); shell_feed(window, '$'); shell_feed(window, ' ');
        dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_A) {
        window->shell_cursor = 0; window->shell_anchor = -1; dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_E) {
        window->shell_cursor = len; window->shell_anchor = -1; dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_U) {
        shell_line_push_undo(window);
        window->shell_input[0] = '\0'; window->shell_input_length = 0;
        window->shell_cursor = 0; window->shell_anchor = -1; dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_K) {
        shell_line_push_undo(window);
        window->shell_input_length = (size_t)window->shell_cursor;
        window->shell_input[window->shell_input_length] = '\0';
        window->shell_anchor = -1; dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_Z) {
        if (window->shell_has_undo) {
            snprintf(window->shell_redo, sizeof(window->shell_redo), "%s",
                window->shell_input);
            window->shell_has_redo = 1;
            shell_line_set(window, window->shell_undo);
            window->shell_has_undo = 0;
        }
        dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_Y) {
        if (window->shell_has_redo) {
            snprintf(window->shell_undo, sizeof(window->shell_undo), "%s",
                window->shell_input);
            window->shell_has_undo = 1;
            shell_line_set(window, window->shell_redo);
            window->shell_has_redo = 0;
        }
        dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_R) {
        window->shell_searching = !window->shell_searching;
        if (!window->shell_searching) window->shell_search[0] = '\0';
        dirty = 1; return;
    }
    if (ctrl_down && code == INPUT_KEY_D) {
        if (len == 0) util_close_window(window);
        return;
    }
'''
data = data[:i] + insert + data[i:]
open(PATH, "wb").write(data.encode("utf-8"))
print("ctrl inserted; linhas:", data.count("\n"))
