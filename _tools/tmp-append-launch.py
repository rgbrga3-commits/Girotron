#!/usr/bin/env python3
"""Anexa shell_prefill_line + assoc_load_from_fat_async ao fim do desktop.c."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
BLOCK = r'''
/* Preenche a linha unica da shell com "prog ficheiro" (sem executar):
 * e' o destino dos ficheiros do Eolita sem associacao. */
static void shell_prefill_line(struct app_window *window, const char *line)
{
    if (window == NULL || line == NULL)
        return;
    snprintf(window->shell_input, sizeof(window->shell_input), "%s", line);
    window->shell_input_length = strlen(window->shell_input);
    window->shell_scroll = 0;
}

/* Le as associacoes do PRIMEIRO FAT/USB acessivel (/GIROTRON.EXT) para a
 * RAM (/var/run/girotron-assoc.txt) -- num filho, nunca no ciclo. Os
 * candidatos sao os mesmos do guardar (assoc_save_all). Nunca no arranque:
 * so' quando o utilizador abre o Eolita. */
static void assoc_load_from_fat_async(struct app_window *window)
{
    util_start_child(window, 4, UTIL_SAVE_PATH,
        "for d in /dev/c0d0p2 /dev/c0d0p0 /dev/c0d0p1 /dev/c0d0p3 "
        "/dev/c0d1p0 /dev/usb_disk2 /dev/usb_disk0; do "
        "m=/mnt/girotron-fat; mkdir -p $m 2>/dev/null; "
        "if mount -t vfat $d $m >/dev/null 2>&1; then "
        "if [ -r $m/GIROTRON.EXT ]; then "
        "cp $m/GIROTRON.EXT /var/run/girotron-assoc.txt 2>/dev/null && "
        "echo \"assoc carregadas de $d:/GIROTRON.EXT\"; "
        "umount $m >/dev/null 2>&1; break; "
        "else umount $m >/dev/null 2>&1; fi; fi; done; "
        "echo assoc verificadas");
}
'''
data = open(PATH, "rb").read().decode("utf-8", "replace")
if "assoc_load_from_fat_async(struct app_window *window)\n{" in data:
    raise SystemExit("ja presente; abortar")
if not data.endswith("\n"):
    data += "\n"
open(PATH, "wb").write((data + BLOCK).encode("utf-8"))
print("launch helpers anexados; linhas:", (data + BLOCK).count("\n"))
