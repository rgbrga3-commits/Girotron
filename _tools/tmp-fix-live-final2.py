#!/usr/bin/env python3
"""Console: reboot/REBOOT/sair/SAIR despacha para desktop_reboot()."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

anchor = """    /* Comando embutido: a sonda nao passa pelo /bin/sh, logo nao pode bloquear"""
assert anchor in data, "ancora sonda nao encontrada"
insert = """    /* reboot / REBOOT / sair / SAIR: reset FORCADO sem esperar nada. */
    if (strcmp(command, "reboot") == 0 || strcmp(command, "REBOOT") == 0 ||
        strcmp(command, "sair") == 0 || strcmp(command, "SAIR") == 0) {
        console_text_append_text(slot, "\\n[reboot forcado...]\\n");
        (void)desktop_reboot(RB_AUTOBOOT);
        dirty = 1;
        return;
    }
"""
data = data.replace(anchor, insert + anchor, 1)
open(PATH, "wb").write(data.encode("utf-8"))
print("console reboot aplicado; linhas:", data.count("\n"))
