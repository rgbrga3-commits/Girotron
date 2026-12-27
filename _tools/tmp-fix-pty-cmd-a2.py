#!/usr/bin/env python3
# tmp-fix-pty-cmd-a2.py - resto do bloco PTY: setas, Ctrl, caracteres
import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read(); o=s
KEY=r'''        if (code == INPUT_KEY_UP_ARROW) {
            if (window->shell_hist_count > 0) {
                if (window->shell_hist_idx < 0) {
                    snprintf(window->shell_saved, sizeof(window->shell_saved), "%s", window->shell_input);
                    window->shell_saved_valid = 1;
                    window->shell_hist_idx = window->shell_hist_count - 1;
                } else if (window->shell_hist_idx > 0) window->shell_hist_idx--;
                shell_line_set(window, window->shell_hist[window->shell_hist_idx]);
            }
            escb[2]='A'; shell_pty_write(window, escb, 3); dirty=1; return;
        }
        if (code == INPUT_KEY_DOWN_ARROW) {
            if (window->shell_hist_idx >= 0) {
                if (window->shell_hist_idx < window->shell_hist_count - 1) {
                    window->shell_hist_idx++;
                    shell_line_set(window, window->shell_hist[window->shell_hist_idx]);
                } else {
                    window->shell_hist_idx = -1;
                    shell_line_set(window, window->shell_saved_valid ? window->shell_saved : "");
                }
            }
            escb[2]='B'; shell_pty_write(window, escb, 3); dirty=1; return;
        }
        if (code == INPUT_KEY_LEFT_ARROW) {
            if (window->shell_cursor > 0) window->shell_cursor--;
            escb[2]='D'; shell_pty_write(window, escb, 3); dirty=1; return;
        }
        if (code == INPUT_KEY_RIGHT_ARROW) {
            if (window->shell_cursor < (int)window->shell_input_length) window->shell_cursor++;
            escb[2]='C'; shell_pty_write(window, escb, 3); dirty=1; return;
        }
        if (ctrl_down && code == INPUT_KEY_C) { b[0]=3; shell_pty_write(window,b,1); return; }
        if (ctrl_down && code == INPUT_KEY_D) { b[0]=4; shell_pty_write(window,b,1); return; }
        if (ctrl_down && code == INPUT_KEY_L) { b[0]=12; shell_pty_write(window,b,1); return; }
        if (ctrl_down && code == INPUT_KEY_U) {
            shell_line_push_undo(window); window->shell_input[0]='\0';
            window->shell_input_length=0; window->shell_cursor=0;
            window->shell_anchor=-1; b[0]=21; shell_pty_write(window,b,1);
            dirty=1; return;
        }
        if (ctrl_down && code == INPUT_KEY_A) {
            window->shell_cursor=0; window->shell_anchor=-1; dirty=1; return; }
        if (ctrl_down && code == INPUT_KEY_E) {
            window->shell_cursor=(int)window->shell_input_length;
            window->shell_anchor=-1; dirty=1; return; }
        {
            char ch2 = llm_event_char(event);
            if (ch2 != 0 && window->shell_input_length < CONSOLE_INPUT_MAX) {
                size_t at=(size_t)window->shell_cursor;
                memmove(window->shell_input+at+1, window->shell_input+at,
                    window->shell_input_length-at+1);
                window->shell_input[at]=ch2; window->shell_input_length++;
                window->shell_cursor++; b[0]=ch2; shell_pty_write(window,b,1);
            }
        }
        dirty=1; return;
'''
m="        /*__PTY_REST__*/\n"
assert s.count(m)==1, s.count(m)
s=s.replace(m, KEY)
assert s!=o and "__PTY_REST__" not in s
io.open(P,'w',encoding='utf-8',errors='surrogateescape',newline='').write(s)
print("OK A2: resto do bloco PTY aplicado, marcador removido")
