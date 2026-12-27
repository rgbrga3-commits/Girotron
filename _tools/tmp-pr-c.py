#!/usr/bin/env python3
# tmp-pr-c.py - (C) util_poll: processos/estado -> partial_window (so a janela)
import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read(); o=s
old=("        w->util_child = -1; w->util_child_kind = 0; dirty = 1;\n"
     "        /* Loop automatico desde o lancar pelo dock: Status e Processos\n"
     "         * releem sozinhos a cada ~1 s, sem ENTER/F5 manual. */\n"
     "        if (w->app == APP_STATUS)\n"
     "            status_refresh(w);\n"
     "        else if (w->app == APP_PROCS)\n"
     "            procs_refresh(w);")
new=("        w->util_child = -1; w->util_child_kind = 0;\n"
     "        /* Processos/Estado (2026-12-15): so os valores mudam. Em vez de\n"
     "         * dirty=1 (ecra todo redesenhado + flush total = a janela piscava e\n"
     "         * a interface ficava instavel), marca-se a janela para redesenho\n"
     "         * PARCIAL: so a sua area e redesenhada e escrita no framebuffer,\n"
     "         * como uma caixa de valores a mudar. O resto do ecra nao e tocado. */\n"
     "        if (w->app == APP_PROCS || w->app == APP_STATUS)\n"
     "            partial_window = i;\n"
     "        else\n"
     "            dirty = 1;\n"
     "        /* Loop automatico desde o lancar pelo dock: Status e Processos\n"
     "         * releem sozinhos a cada ~1 s, sem ENTER/F5 manual. */\n"
     "        if (w->app == APP_STATUS)\n"
     "            status_refresh(w);\n"
     "        else if (w->app == APP_PROCS)\n"
     "            procs_refresh(w);")
c=s.count(old); assert c==1, "esperava 1, encontrei %d"%c
s=s.replace(old,new)
assert s!=o
io.open(P,'w',encoding='utf-8',errors='surrogateescape',newline='').write(s)
print("C OK | partial_window = i:", s.count("partial_window = i;"),
      "| dirty = 1 (restantes util):", s.count("            dirty = 1;\n        /* Loop automatico"))
