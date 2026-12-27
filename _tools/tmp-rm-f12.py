#!/usr/bin/env python3
# tmp-rm-f12.py - retira o F12 (panico) inventado da shell; nada mais muda
import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read(); o=s

# 1) bloco F12 da shell_key (so o da shell: texto exacto)
b1 = """    if (code == INPUT_KEY_F12) {
        if (window->shell_pty_active) shell_pty_stop(window);
        util_close_window(window); return;
    }
"""
assert s.count(b1)==1, s.count(b1)
s = s.replace(b1, "")

# 2) textos de ajuda/inicio
r = [
 ('"F12 panico  ESC fecha",', '"ESC fecha",'),
 ('"ENTER executa  Ctrl+V cola+executa  F2 PTY  F12 panico  PgUp/PgDn rola  ESC fecha",',
  '"ENTER executa  Ctrl+V cola+executa  F2 PTY  PgUp/PgDn rola  ESC fecha",'),
 ('"byte-a-byte. F2 desliga, F12 panico, "', '"byte-a-byte. F2 desliga, "'),
]
for a,b in r:
    assert s.count(a)==1, (a[:30], s.count(a))
    s = s.replace(a,b)

assert s!=o and "F12 panico" not in s and "INPUT_KEY_F12) {\n        if (window->shell_pty_active)" not in s
io.open(P,'w',encoding='utf-8',errors='surrogateescape',newline='').write(s)
print("OK: F12 removido da shell (case F12 generico de 6558 intocado)")
print("F12 panico restantes:", s.count("F12 panico"), "| Shell CMD:", s.count("Shell CMD"))
