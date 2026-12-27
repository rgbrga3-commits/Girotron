#!/usr/bin/env python3
"""Install -> atalho no ambiente (<prefixo>/pkgin/atalhos/<nome>.origem)."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_pkg.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")
old = '''    /* Regista o que extraiu, para o `remove` apagar exatamente isso. */
    {
        char *lines = NULL;
        size_t length = 0;
        manifest_lines(data, length, &lines);
        (void)lines;
        (void)length;
    }'''
if old not in data:
    # fallback: ancora simples no fim do install
    old2 = '    fprintf(out, "instalado %s em %s\\n", name, conf->prefix);'
    i = data.find(old2)
    if i < 0:
        raise SystemExit("ancora install nao encontrada")
    ins = old2 + '''
    {
        char adir[512], apath[512], exe[512];
        FILE *af;
        snprintf(adir, sizeof(adir), "%s/pkgin/atalhos", conf->prefix);
        (void)mkdir_tree(adir);
        snprintf(exe, sizeof(exe), "%s/bin/%s", conf->prefix, name);
        if (access(exe, X_OK) != 0)
            snprintf(exe, sizeof(exe), "%s/bin/%s", conf->prefix, entry->name);
        snprintf(apath, sizeof(apath), "%s/%s.origem", adir, name);
        af = fopen(apath, "w");
        if (af != NULL) {
            fprintf(af, "/\\n%s\\n", exe);
            (void)fclose(af);
            fprintf(out, "atalho no ambiente: %s (lanca %s)\\n", name, exe);
        }
    }'''
    data = data[:i] + ins + data[i+len(old2):]
else:
    new = old + '''
    {
        char adir[512], apath[512], exe[512];
        FILE *af;
        snprintf(adir, sizeof(adir), "%s/pkgin/atalhos", conf->prefix);
        (void)mkdir_tree(adir);
        snprintf(exe, sizeof(exe), "%s/bin/%s", conf->prefix, name);
        if (access(exe, X_OK) != 0)
            snprintf(exe, sizeof(exe), "%s/bin/%s", conf->prefix, entry->name);
        snprintf(apath, sizeof(apath), "%s/%s.origem", adir, name);
        af = fopen(apath, "w");
        if (af != NULL) {
            fprintf(af, "/\\n%s\\n", exe);
            (void)fclose(af);
            fprintf(out, "atalho no ambiente: %s (lanca %s)\\n", name, exe);
        }
    }'''
    data = data.replace(old, new, 1)
open(PATH, "wb").write(data.encode("utf-8"))
print("atalho instalado; linhas:", data.count("\n"))
