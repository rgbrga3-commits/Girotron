#!/usr/bin/env python3
"""Anexa o bloco Associacoes (parte A: dados) ao fim do desktop.c."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
BLOCK = r'''
/* ---------------- Associacoes de ficheiros (letra 'A') ---------------- */

static assoc_entry_t assoc_entries[ASSOC_MAX];
static int assoc_count;

static void assoc_reload_ram(struct app_window *window)
{
    int n = assoc_load_file(ASSOC_PATH_RAM, assoc_entries, ASSOC_MAX);
    assoc_count = (n < 0) ? 0 : n;
    window->util_count = assoc_count;
    if (assoc_count > 0)
        snprintf(window->util_status, sizeof(window->util_status),
            "%d associacao(oes) em %s", assoc_count, ASSOC_PATH_RAM);
    else
        snprintf(window->util_status, sizeof(window->util_status),
            "sem associacoes: crie a primeira (ex.: wav -> player)");
}

static void assoc_apply(struct app_window *window)
{
    int i;
    if (window->util_ext_len == 0 || window->util_prog_len == 0) {
        snprintf(window->util_status, sizeof(window->util_status),
            "extensao e programa sao obrigatorios");
        dirty = 1; return;
    }
    for (i = 0; i < assoc_count; i++) {
        if (strcmp(assoc_entries[i].ext, window->util_ext) == 0) {
            snprintf(assoc_entries[i].prog,
                sizeof(assoc_entries[i].prog), "%s", window->util_prog);
            snprintf(window->util_status, sizeof(window->util_status),
                "atualizado: %s -> %s", window->util_ext, window->util_prog);
            dirty = 1; return;
        }
    }
    if (assoc_count < ASSOC_MAX) {
        snprintf(assoc_entries[assoc_count].ext,
            sizeof(assoc_entries[assoc_count].ext), "%s", window->util_ext);
        snprintf(assoc_entries[assoc_count].prog,
            sizeof(assoc_entries[assoc_count].prog), "%s", window->util_prog);
        assoc_count++;
        window->util_count = assoc_count;
        snprintf(window->util_status, sizeof(window->util_status),
            "criado: %s -> %s (F5 guarda)", window->util_ext,
            window->util_prog);
    } else {
        snprintf(window->util_status, sizeof(window->util_status),
            "lista cheia (%d)", ASSOC_MAX);
    }
    dirty = 1;
}

static void assoc_save_all(struct app_window *window)
{
    FILE *file = fopen(ASSOC_PATH_RAM, "w");
    int i;
    if (file != NULL) {
        for (i = 0; i < assoc_count; i++)
            fprintf(file, "%s=%s\n", assoc_entries[i].ext,
                assoc_entries[i].prog);
        (void)fclose(file);
    }
    util_start_child(window, 3, UTIL_SAVE_PATH,
        "for d in /dev/c0d0p2 /dev/c0d0p0 /dev/c0d0p1 /dev/c0d0p3 "
        "/dev/c0d1p0 /dev/usb_disk2 /dev/usb_disk0; do "
        "m=/mnt/girotron-fat; mkdir -p $m 2>/dev/null; "
        "if mount -t vfat $d $m >/dev/null 2>&1; then "
        "cp /var/run/girotron-assoc.txt $m/GIROTRON.EXT 2>/dev/null && "
        "echo guardado na FAT $d; "
        "umount $m >/dev/null 2>&1; break; fi; done; "
        "echo guardado em /var/run/girotron-assoc.txt");
}
'''
data = open(PATH, "rb").read().decode("utf-8", "replace")
if "ASSOCIACOES DE FICHEIROS (letra 'A')" in data:
    raise SystemExit("bloco ja presente; abortar")
if not data.endswith("\n"):
    data += "\n"
open(PATH, "wb").write((data + BLOCK).encode("utf-8"))
print("parte A anexada; linhas:", (data + BLOCK).count("\n"))
