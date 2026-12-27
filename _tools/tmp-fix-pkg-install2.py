#!/usr/bin/env python3
"""Install -> atalho: insere apos a linha 'instalado ... entradas'."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_pkg.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")
anchor = 'fprintf(out, "instalado %s %s: %u entradas em %s\\n", entry->name,'
i = data.find(anchor)
if i < 0:
    raise SystemExit("ancora nao encontrada")
# fim da instrucao (proximo "return 0;" depois dela)
j = data.find("return 0;", i)
if j < 0:
    raise SystemExit("return 0 nao encontrado")
insert = r'''    {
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
            fprintf(af, "/\n%s\n", exe);
            (void)fclose(af);
            fprintf(out, "atalho no ambiente: %s (lanca %s)\n", name, exe);
        }
    }
'''
data = data[:j] + insert + data[j:]
open(PATH, "wb").write(data.encode("utf-8"))
print("atalho inserido antes do return 0; linhas:", data.count("\n"))
