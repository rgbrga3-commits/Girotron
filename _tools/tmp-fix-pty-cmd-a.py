#!/usr/bin/env python3
# tmp-fix-pty-cmd-a.py - shell_key: F12 panico + F2 + PTY ENTER/BACKSPACE/TAB
import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read(); o=s
KEY=r'''    if (code == INPUT_KEY_F12) {
        if (window->shell_pty_active) shell_pty_stop(window);
        util_close_window(window); return;
    }
    if (code == INPUT_KEY_F2) {
        if (window->shell_pty_active) shell_pty_stop(window);
        else { window->shell_pty_restarts = 0; (void)shell_pty_start(window); }
        return;
    }
    if (window->shell_pty_active) {
        char b[1]; char escb[3]; escb[0]=(char)27; escb[1]='[';
        if (ctrl_down && code == INPUT_KEY_V) { shell_paste_and_run(window); return; }
        if (code == INPUT_KEY_ENTER) {
            char line[CONSOLE_INPUT_MAX + 1]; int slot2 = (int)(window - windows);
            size_t ln = window->shell_input_length;
            while (ln > 0 && window->shell_input[ln - 1] == ' ') ln--;
            window->shell_input[ln] = '\0'; window->shell_input_length = ln;
            if (ln == 0) { shell_pty_write(window, "\n", 1); dirty = 1; return; }
            snprintf(line, sizeof(line), "%s", window->shell_input);
            shell_hist_push(window, line);
            if (shell_pty_intercept(window, line)) {
                size_t li; console_text_append_text(slot2, "$ ");
                for (li = 0; line[li] != '\0'; li++)
                    console_text_append(slot2, &line[li], 1);
                console_text_append_text(slot2, "\n");
                shell_pty_write(window, "\n", 1);
            } else {
                shell_pty_write(window, line, strlen(line));
                shell_pty_write(window, "\n", 1);
            }
            window->shell_input[0]='\0'; window->shell_input_length=0;
            window->shell_cursor=0; window->shell_anchor=-1;
            window->shell_hist_idx=-1; window->shell_saved_valid=0;
            window->shell_scroll=0; dirty = 1; return;
        }
        if (code == INPUT_KEY_BACKSPACE) {
            if (window->shell_cursor > 0) {
                memmove(window->shell_input + window->shell_cursor - 1,
                    window->shell_input + window->shell_cursor,
                    window->shell_input_length - (size_t)window->shell_cursor + 1);
                window->shell_input_length--; window->shell_cursor--;
            }
            b[0]=8; shell_pty_write(window, b, 1); dirty=1; return;
        }
        if (code == INPUT_KEY_TAB) { b[0]=9; shell_pty_write(window,b,1); return; }
        /*__PTY_REST__*/
    }

'''
a1="    if (code == INPUT_KEY_F2) {"; a2="    if (ctrl_down && code == INPUT_KEY_V) { shell_paste_and_run(window); return; }"
assert s.count(a1)==1 and s.count(a2)==1, (s.count(a1), s.count(a2))
i1=s.index(a1); i2=s.index(a2); assert i1<i2
s=s[:i1]+KEY+s[i2:]
assert s!=o
io.open(P,'w',encoding='utf-8',errors='surrogateescape',newline='').write(s)
print("OK A1: F12/F2/ENTER aplicado (marcador __PTY_REST__ presente)")
