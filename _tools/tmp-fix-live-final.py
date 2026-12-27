#!/usr/bin/env python3
"""Shell editor continuo (1a linha), reboot cmd, Status/Procs vivos."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# ---------- 1) shell_feed: '\n' comita SEMPRE (editor continuo) ----------
old_nl = """    if (c == '\\n') {
        window->shell_cx = 0; window->shell_cy++;
        if (window->shell_cy >= SHELL_ROWS_MAX) {
            shell_commit_line(window);
            shell_scroll_up(window);
            window->shell_cy = SHELL_ROWS_MAX - 1;
        }
        return;
    }"""
new_nl = """    if (c == '\\n') {
        window->shell_cx = 0; window->shell_cy++;
        if (window->shell_cy >= SHELL_ROWS_MAX) {
            shell_commit_line(window);
            shell_scroll_up(window);
            window->shell_cy = SHELL_ROWS_MAX - 1;
        } else {
            /* Linha fechada no meio do ecrã: comita já, para o texto cair
             * sempre em seguimento (editor que se enche de cima para baixo). */
            shell_commit_line(window);
        }
        return;
    }"""
assert old_nl in data, "bloco nl nao encontrado"
data = data.replace(old_nl, new_nl, 1)

# ---------- 2) shell_launch_line: reboot/REBOOT/sair/SAIR forçado ----------
old_known = """    /* pkgin/pkgsrc e comandos MINIX conhecidos: canal capturado. */"""
new_known = """    /* reboot / REBOOT / sair / SAIR (caixa alta ou baixa): reset FORCADO
     * sem esperar nada -- reutiliza desktop_reboot() (caminho forcado:
     * service down em fundo + SIGKILL + sync + /sbin/reboot, sem sleep). */
    if (strcmp(cmd, "reboot") == 0 || strcmp(cmd, "REBOOT") == 0 ||
        strcmp(cmd, "sair") == 0 || strcmp(cmd, "SAIR") == 0) {
        console_text_append_text(slot, "[reboot forcado...]\\n");
        (void)desktop_reboot(RB_AUTOBOOT);
        return 1;
    }
    /* pkgin/pkgsrc e comandos MINIX conhecidos: canal capturado. */"""
assert old_known in data, "ancora known nao encontrada"
data = data.replace(old_known, new_known, 1)

open(PATH, "wb").write(data.encode("utf-8"))
print("feed continuo + reboot cmd aplicados; linhas:", data.count("\n"))
