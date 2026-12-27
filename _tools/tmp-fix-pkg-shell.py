#!/usr/bin/env python3
"""Integra pkgin/pkgsrc na shell: classificacao + TAB."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

# 1) shell_is_gui_binary: pkgin/pkgsrc sao utilitarios de texto (capturados)
old_gui = '''static int shell_is_gui_binary(const char *cmd)
{
    static const char *const guis[] = {'''
new_gui = '''static int shell_is_gui_binary(const char *cmd)
{
    /* pkgsrc/pkgin sao utilitarios de texto: correm pelo canal capturado
     * (ou no PTY byte-a-byte), nunca como "binario GUI" directo. */
    if (cmd != NULL &&
        (strcmp(cmd, "pkgin") == 0 || strcmp(cmd, "girotron_pkgin") == 0 ||
         strcmp(cmd, "/usr/bin/pkgin") == 0 ||
         strcmp(cmd, "/usr/bin/girotron_pkgin") == 0 ||
         strncmp(cmd, "pkg_", 4) == 0 ||
         strncmp(cmd, "pkgin_", 6) == 0))
        return 0;
    static const char *const guis[] = {'''
assert old_gui in data, "ancora gui nao encontrada"
data = data.replace(old_gui, new_gui, 1)

# 2) shell_prog_exists: pkgin embutido conta como existente (capturado)
old_exists = "static int shell_prog_exists(const char *prog)\n{"
new_exists = """static int shell_prog_exists(const char *prog)
{
    /* pkgin embutido (girotron_pkg.c) nao e' um ficheiro separado: conta
     * como comando disponivel para a shell/console o despacharem. */
    if (prog != NULL &&
        (strcmp(prog, "pkgin") == 0 || strcmp(prog, "girotron_pkgin") == 0))
        return 1;
"""
assert old_exists in data, "ancora exists nao encontrada"
data = data.replace(old_exists, new_exists, 1)

# 3) TAB autocompletar: acrescentar subcomandos pkgin/pkgsrc a lista
old_cmds = '''            "cat ", "ls ", "ps ", "dir ", "sonda", "eolita ",
            "player ", "sh ", "kill ", "df ", "netstat ", "ping ",
            "reboot", "poweroff", NULL'''
new_cmds = '''            "cat ", "ls ", "ps ", "dir ", "sonda", "eolita ",
            "player ", "sh ", "kill ", "df ", "netstat ", "ping ",
            "reboot", "poweroff",
            "pkgin update", "pkgin list ", "pkgin search ",
            "pkgin install ", "pkgin remove ", "pkgin installed",
            "pkgin_all update", "pkgin_cd ", "pkgin_sets ",
            "pkg_add ", "pkg_delete ", "pkg_info ", "pkg_create ",
            NULL'''
assert old_cmds in data, "ancora cmds nao encontrada"
data = data.replace(old_cmds, new_cmds, 1)

open(PATH, "wb").write(data.encode("utf-8"))
print("pkgin integrado (classificacao + TAB); linhas:", data.count("\n"))
