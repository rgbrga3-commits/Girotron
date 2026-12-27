#!/usr/bin/env python3
"""Liga o PTY a shell_key/shell_poll (F2 alterna; teclas byte-a-byte)."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# 1) shell_poll_run -> + shell_pty_poll dentro do loop da shell_poll
old1 = "        shell_poll_run(w);\n"
i = data.rfind(old1)
if i < 0:
    raise SystemExit("anchor shell_poll_run nao encontrada")
data = data[:i] + "        shell_poll_run(w);\n        shell_pty_poll(w);\n" + data[i+len(old1):]

# 2) F2 + encaminhamento byte-a-byte no inicio de shell_key (apos ESC)
anchor2 = "    if (event->code == INPUT_KEY_ESCAPE) { util_close_window(window); return; }"
# a ancora aparece varias vezes; usar a da shell_key (a ultima antes do Ctrl+V)
k = data.rfind(anchor2)
if k < 0:
    raise SystemExit("ancora ESC nao encontrada")
insert = r'''    if (code == INPUT_KEY_F2) {
        if (window->shell_pty_active)
            shell_pty_stop(window);
        else
            (void)shell_pty_start(window);
        return;
    }
    if (window->shell_pty_active) {
        char b[1];
        if (code == INPUT_KEY_ENTER) { b[0] = '\n'; shell_pty_write(window, b, 1); return; }
        if (code == INPUT_KEY_BACKSPACE) { b[0] = '\b'; shell_pty_write(window, b, 1); return; }
        if (code == INPUT_KEY_TAB) { b[0] = '\t'; shell_pty_write(window, b, 1); return; }
        if (code == INPUT_KEY_UP_ARROW) { shell_pty_write(window, "\033[A", 3); return; }
        if (code == INPUT_KEY_DOWN_ARROW) { shell_pty_write(window, "\033[B", 3); return; }
        if (code == INPUT_KEY_RIGHT_ARROW) { shell_pty_write(window, "\033[C", 3); return; }
        if (code == INPUT_KEY_LEFT_ARROW) { shell_pty_write(window, "\033[D", 3); return; }
        if (ctrl_down && code == INPUT_KEY_C) { b[0] = 3; shell_pty_write(window, b, 1); return; }
        if (ctrl_down && code == INPUT_KEY_D) { b[0] = 4; shell_pty_write(window, b, 1); return; }
        if (ctrl_down && code == INPUT_KEY_L) { b[0] = 12; shell_pty_write(window, b, 1); return; }
        {
            char ch2 = llm_event_char(event);
            if (ch2 != 0) { b[0] = ch2; shell_pty_write(window, b, 1); }
        }
        dirty = 1;
        return;
    }
'''
data = data[:k+len(anchor2)] + "\n" + insert + data[k+len(anchor2):]
open(PATH, "wb").write(data.encode("utf-8"))
print("pty ligado; linhas:", data.count("\n"))
