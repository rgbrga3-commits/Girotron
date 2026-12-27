#!/usr/bin/env python3
"""Liga shell_poll_run ao poll e acrescenta navegacao/historico a shell_key."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# 1) shell_poll_run no fim de shell_poll (antes do fecho da funcao)
old_poll_end = "static void shell_poll(void)\n{"
i = data.rfind(old_poll_end)
if i < 0:
    raise SystemExit("shell_poll nao encontrada")
j = data.find("\n}\n", i)
if j < 0:
    raise SystemExit("fim shell_poll nao encontrado")
insert_poll = "    shell_poll_run(w);\n"
data = data[:j] + insert_poll + data[j:]

# 2) navegacao/historico/seleccao: inserir antes do ENTER simples da shell_key
anchor = "    if (event->code == INPUT_KEY_ENTER) { shell_run(window); return; }"
k = data.rfind(anchor)
if k < 0:
    raise SystemExit("ancora ENTER nao encontrada")
nav = r'''    if (code == INPUT_KEY_HOME) {
        window->shell_cursor = 0;
        if (!shift_down) window->shell_anchor = -1;
        dirty = 1; return;
    }
    if (code == INPUT_KEY_END) {
        window->shell_cursor = len;
        if (!shift_down) window->shell_anchor = -1;
        dirty = 1; return;
    }
    if (code == INPUT_KEY_LEFT_ARROW) {
        if (shift_down && window->shell_anchor < 0)
            window->shell_anchor = window->shell_cursor;
        if (window->shell_cursor > 0) window->shell_cursor--;
        if (!shift_down) window->shell_anchor = -1;
        dirty = 1; return;
    }
    if (code == INPUT_KEY_RIGHT_ARROW) {
        if (shift_down && window->shell_anchor < 0)
            window->shell_anchor = window->shell_cursor;
        if (window->shell_cursor < len) window->shell_cursor++;
        if (!shift_down) window->shell_anchor = -1;
        dirty = 1; return;
    }
    if (code == INPUT_KEY_UP_ARROW) {
        if (window->shell_hist_count == 0) return;
        if (window->shell_hist_idx < 0) {
            snprintf(window->shell_saved, sizeof(window->shell_saved), "%s",
                window->shell_input);
            window->shell_saved_valid = 1;
            window->shell_hist_idx = window->shell_hist_count - 1;
        } else if (window->shell_hist_idx > 0) {
            window->shell_hist_idx--;
        }
        shell_line_push_undo(window);
        shell_line_set(window, window->shell_hist[window->shell_hist_idx]);
        dirty = 1; return;
    }
    if (code == INPUT_KEY_DOWN_ARROW) {
        if (window->shell_hist_idx < 0) return;
        if (window->shell_hist_idx + 1 < window->shell_hist_count) {
            window->shell_hist_idx++;
            shell_line_push_undo(window);
            shell_line_set(window,
                window->shell_hist[window->shell_hist_idx]);
        } else {
            window->shell_hist_idx = -1;
            shell_line_push_undo(window);
            shell_line_set(window,
                window->shell_saved_valid ? window->shell_saved : "");
        }
        dirty = 1; return;
    }
    if (code == INPUT_KEY_F8) {
        int hi;
        for (hi = window->shell_hist_count - 1; hi >= 0; hi--) {
            if (strstr(window->shell_hist[hi],
                       window->shell_input) != NULL) {
                shell_line_push_undo(window);
                shell_line_set(window, window->shell_hist[hi]);
                window->shell_hist_idx = hi;
                break;
            }
        }
        dirty = 1; return;
    }
    if (code == INPUT_KEY_TAB) {
        static const char *const cmds[] = {
            "cat ", "ls ", "ps ", "dir ", "sonda", "eolita ",
            "player ", "sh ", "kill ", "df ", "netstat ", "ping ",
            "reboot", "poweroff", NULL
        };
        char best[CONSOLE_INPUT_MAX + 1];
        size_t bestlen = 0;
        int ci;
        best[0] = '\0';
        for (ci = 0; cmds[ci] != NULL; ci++) {
            size_t cl = strlen(cmds[ci]), kk = 0;
            while (kk < (size_t)len && kk < cl &&
                   window->shell_input[kk] == cmds[ci][kk]) kk++;
            if (kk == (size_t)len && cl > bestlen) {
                snprintf(best, sizeof(best), "%s", cmds[ci]);
                bestlen = cl;
            }
        }
        if (bestlen > (size_t)len) {
            shell_line_push_undo(window);
            shell_line_set(window, best);
        }
        dirty = 1; return;
    }
'''
data = data[:k] + nav + data[k:]
open(PATH, "wb").write(data.encode("utf-8"))
print("nav+poll inseridos; linhas:", data.count("\n"))
