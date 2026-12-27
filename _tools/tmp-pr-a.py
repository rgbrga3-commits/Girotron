#!/usr/bin/env python3
# tmp-pr-a.py - (A) flags parciais + extrair draw_taskbar() de draw_desktop
import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read(); o=s
def rep(old,new,n=1):
    global s
    c=s.count(old); assert c==n, "esperava %d, encontrei %d: %r"%(n,c,old[:70])
    s=s.replace(old,new)
# 1) flags
rep("static int dirty = 1;\nstatic int input_failed;",
    "static int dirty = 1;\n"
    "/* Redesenho parcial (2026-12-15): em vez de redesenhar e escrever o ecra\n"
    " * TODO a cada actualizacao (relogio, gestor de processos) -- o que fazia a\n"
    " * janela piscar e a interface ficar instavel -- marca-se SO a regiao que\n"
    " * muda (barra de tarefas ou uma janela) e escrevem-se so as suas linhas no\n"
    " * framebuffer. E o equivalente a uma caixa de valores a mudar. */\n"
    "static int partial_window = -1;   /* slot da janela a redesenhar, ou -1 */\n"
    "static int partial_taskbar;       /* 1 = redesenhar so a barra de tarefas */\n"
    "static int input_failed;")
# 2) extrair a barra
start_anchor = "    fill_rect(0, 0, (int)screen_width, 30, rgb(15, 23, 42));\n    /* Barra de tarefas:"
end_marker   = "    for (i = 0; i < z_count; i++)\n        draw_window(z_order[i]);"
si = s.index(start_anchor); ei = s.index(end_marker, si)
block = s[si:ei]
assert block.rstrip().endswith("}"), block[-40:]
func = ("/*\n"
        " * Barra de tarefas (topo do ecra): relogio, modo de video e icones de\n"
        " * estado. Extraida de draw_desktop (2026-12-15) para permitir o\n"
        " * redesenho PARCIAL: quando so o relogio muda, desenha-se so esta faixa\n"
        " * em vez do ecra todo, evitando as piscadelas do flush total.\n"
        " */\n"
        "static void draw_taskbar(void)\n{\n"
        + block.rstrip("\n") + "\n}\n\n")
s = s[:si] + "    draw_taskbar();\n\n" + s[ei:]
rep("static void draw_desktop(void)\n{\n    int i;",
    func + "static void draw_desktop(void)\n{\n    int i;")
assert s!=o
io.open(P,'w',encoding='utf-8',errors='surrogateescape',newline='').write(s)
print("A OK | draw_taskbar:", s.count("static void draw_taskbar(void)"),
      "| chamadas draw_taskbar():", s.count("draw_taskbar();"),
      "| partial_window:", s.count("partial_window"))
