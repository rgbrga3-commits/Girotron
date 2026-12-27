#!/usr/bin/env python3
"""Shell cmd (parte C): remove F5 manual do Status/Processos."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")

old1 = """    if (event->code == INPUT_KEY_ENTER || event->code == INPUT_KEY_F5)
        status_refresh(window);"""
assert old1 in data, "ancora status_key nao encontrada"
data = data.replace(old1, "    /* Sem F5: loop automatico via util_poll. */", 1)

old2 = """    if (event->code == INPUT_KEY_ENTER || event->code == INPUT_KEY_F5) {
        procs_refresh(window); return;
    }"""
assert old2 in data, "ancora procs_key nao encontrada"
data = data.replace(old2, "    /* Sem F5/ENTER manuais: loop automatico via util_poll. */", 1)

pairs = [
    ('"Sem leitura ainda: ENTER ou F5 para ler /proc e /dev."',
     '"A ler /proc e /dev (loop automatico)..."'),
    ('"Sem leitura ainda: ENTER ou F5 para ler os processos."',
     '"A ler /proc (loop automatico)..."'),
    ('"[ATUALIZAR] ENTER/F5 rele o estado"',
     '"loop automatico ~1s (sem F5)"'),
    ('"SETAS escolhem  ENTER/F5 atualiza  K = KIL (so utilizador)"',
     '"SETAS escolhem  K = KIL (loop automatico)"'),
]
for a, b in pairs:
    if a in data:
        data = data.replace(a, b, 1)
    else:
        print("aviso: texto nao encontrado:", a[:40])

open(PATH, "wb").write(data.encode("utf-8"))
print("sem F5 aplicado; linhas:", data.count("\n"))
