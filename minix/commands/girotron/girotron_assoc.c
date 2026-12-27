/*
 * girotron_assoc - implementacao (so texto; a leitura/escrita FAT e' do
 * chamador, que ja tem gfat aberto na janela do Eolita / no filho).
 */
#include <ctype.h>
#include <stdio.h>
#include <string.h>

#include "girotron_assoc.h"

static void assoc_lower(char *s)
{
    for (; *s != '\0'; s++)
        *s = (char)tolower((unsigned char)*s);
}

int assoc_ext_of(const char *name, char *out, size_t out_size)
{
    const char *dot;
    const char *slash;
    size_t n;

    if (name == NULL || out == NULL || out_size == 0)
        return 0;
    out[0] = '\0';
    slash = strrchr(name, '/');
    dot = strrchr(name, '.');
    if (dot == NULL || dot == name || (slash != NULL && dot < slash))
        return 0;
    dot++;
    n = strlen(dot);
    if (n == 0 || n >= out_size)
        return 0;
    memcpy(out, dot, n + 1);
    assoc_lower(out);
    return 1;
}

int assoc_load_file(const char *path, assoc_entry_t *out, int max_entries)
{
    FILE *file;
    char line[256];
    int count = 0;

    if (path == NULL || out == NULL || max_entries <= 0)
        return -1;
    file = fopen(path, "r");
    if (file == NULL)
        return -1;
    while (count < max_entries && fgets(line, sizeof(line), file) != NULL) {
        char *eq;
        char *prog;
        size_t n;

        /* corta comentarios e espacos finais */
        n = strlen(line);
        while (n > 0 && (line[n - 1] == '\n' || line[n - 1] == '\r' ||
                         line[n - 1] == ' ' || line[n - 1] == '\t'))
            line[--n] = '\0';
        if (line[0] == '\0' || line[0] == '#')
            continue;
        eq = strchr(line, '=');
        if (eq == NULL || eq == line)
            continue;
        prog = eq + 1;
        while (*prog == ' ' || *prog == '\t')
            prog++;
        if (*prog == '\0')
            continue;
        *eq = '\0';
        {
            char *end = eq - 1;
            while (end > line && (*end == ' ' || *end == '\t'))
                *end-- = '\0';
        }
        assoc_lower(line);
        if (strlen(line) >= sizeof(out[count].ext) ||
            strlen(prog) >= sizeof(out[count].prog))
            continue;
        snprintf(out[count].ext, sizeof(out[count].ext), "%s", line);
        snprintf(out[count].prog, sizeof(out[count].prog), "%s", prog);
        count++;
    }
    (void)fclose(file);
    return count;
}

int assoc_find(const assoc_entry_t *entries, int count, const char *ext,
               char *out, size_t out_size)
{
    int i;

    if (entries == NULL || ext == NULL || out == NULL || out_size == 0)
        return 0;
    for (i = 0; i < count; i++) {
        if (strcmp(entries[i].ext, ext) == 0) {
            snprintf(out, out_size, "%s", entries[i].prog);
            return 1;
        }
    }
    return 0;
}
