#!/usr/bin/env python3
"""Reescreve o eolite_enter: binario -> associado -> shell colorida -> texto."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

old_start = "static void eolite_enter(struct app_window *window, int slot)\n{"
start = data.rfind(old_start)
if start < 0:
    raise SystemExit("eolite_enter nao encontrado")
end_marker = "    window->eolite_mode = EOLITE_MODE_PREVIEW;\n}\n"
end = data.find(end_marker, start)
if end < 0:
    raise SystemExit("fim de eolite_enter nao encontrado")
end += len(end_marker)
old = data[start:end]
print("bloco antigo:", len(old), "caracteres")

new = r'''static int eolite_is_executable(struct app_window *window, const char *name)
{
    char full[EOLITE_PATH_MAX * 2];
    struct stat st;

    if (name == NULL || name[0] == '\0')
        return 0;
    if (eolite_minix_backend(window)) {
        if (!eolite_full_path(window, name, full, sizeof(full)))
            snprintf(full, sizeof(full), "%s", name);
        if (stat(full, &st) != 0)
            return 0;
        return (st.st_mode & 0111) != 0;
    }
    /* Backend FAT/NTFS: sem modo executavel fiavel; o arranque vai pelo
     * programa associado ou pela shell colorida. */
    return 0;
}

static void eolite_enter(struct app_window *window, int slot)
{
    eolite_item_t *item = eolite_selected_item(window, slot);
    char ext[ASSOC_EXT_MAX];
    char prog[ASSOC_PROG_MAX];
    char full[EOLITE_PATH_MAX * 2];
    assoc_entry_t entries[ASSOC_MAX];
    int nassoc;

    if (item == NULL)
        return;
    if ((item->attr & GFAT_ATTR_DIRECTORY) != 0) {
        eolite_descend(window, slot, item->name, item->cluster);
        return;
    }
    if (!eolite_full_path(window, item->name, full, sizeof(full)))
        snprintf(full, sizeof(full), "%s", item->name);

    /* 1) Binario compativel: executa directo na interface (filho, sem
     *    bloquear o ciclo) com o proprio caminho como argv[0]. */
    if (eolite_is_executable(window, item->name)) {
        pid_t child = fork();
        if (child == 0) {
            execl(full, full, (char *)NULL);
            _exit(127);
        }
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "a executar %s", item->name);
        return;
    }

    /* 2) Programa associado a extensao: lanca-o com o ficheiro como
     *    parametro (ex.: wav -> /usr/bin/player <ficheiro>). */
    nassoc = assoc_load_file(ASSOC_PATH_RAM, entries, ASSOC_MAX);
    if (nassoc > 0 && assoc_ext_of(item->name, ext, sizeof(ext)) &&
        assoc_find(entries, nassoc, ext, prog, sizeof(prog))) {
        pid_t child = fork();
        if (child == 0) {
            execl(prog, prog, full, (char *)NULL);
            _exit(127);
        }
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%s -> %s", ext, prog);
        return;
    }

    /* 3) Sem programa: abre a SHELL COLORIDA com a linha ja escrita
     *    ("prog ficheiro" pronto a executar com ENTER) -- o mesmo para o
     *    console, que recebe a linha unica. So texto legivel cai na
     *    previa quando nao ha forma de o executar. */
    {
        int is_text = 0;
        size_t i;
        for (i = 0; item->name[i] != '\0'; i++) {
            const char *txt_exts[] = { ".txt", ".log", ".md", ".c", ".h", NULL };
            int k;
            for (k = 0; txt_exts[k] != NULL; k++) {
                size_t nl = strlen(item->name), el = strlen(txt_exts[k]);
                if (nl >= el && strcmp(item->name + nl - el, txt_exts[k]) == 0)
                    is_text = 1;
            }
            break;
        }
        if (!is_text) {
            int sslot = open_window(APP_SHELL);
            if (sslot >= 0) {
                char line[CONSOLE_INPUT_MAX + 1];
                snprintf(line, sizeof(line), "%s %s", item->name, full);
                shell_prefill_line(&windows[sslot], line);
                snprintf(window->eolite_message,
                    sizeof(window->eolite_message),
                    "shell: %s", item->name);
                return;
            }
        }
    }
    if (eolite_read_text(window, slot, item) < 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "nao foi possivel ler %s", item->name);
        return;
    }
    snprintf(window->eolite_input, sizeof(window->eolite_input), "%s",
        item->name);
    window->eolite_input_length = (int)strlen(window->eolite_input);
    window->eolite_mode = EOLITE_MODE_PREVIEW;
}
'''
data = data[:start] + new + data[end:]
open(PATH, "wb").write(data.encode("utf-8"))
print("eolite_enter reescrito; linhas:", data.count("\n"))
