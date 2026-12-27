#!/usr/bin/env python3
"""Shell cmd (parte A): console_poll tambem APP_SHELL."""
PATH = "/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c"
data = open(PATH, "rb").read().decode("utf-8", "replace")
old = """        if (!window->open || window->app != APP_TERMINAL ||
            !window->console_running)
            continue;"""
new = """        if (!window->open ||
            (window->app != APP_TERMINAL && window->app != APP_SHELL) ||
            !window->console_running)
            continue;"""
assert old in data, "ancora console_poll nao encontrada"
data = data.replace(old, new, 1)
open(PATH, "wb").write(data.encode("utf-8"))
print("console_poll APP_SHELL ok")
