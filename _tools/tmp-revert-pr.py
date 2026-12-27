#!/usr/bin/env python3
# tmp-revert-pr.py - REVERTE o redesenho parcial (tmp-pr-a/b/c) que quebrou o
# gestor de processos e o assistente de IA (chat ficava em "A gerar": as
# janelas dependiam do redesenho total a cada segundo do relogio).
import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read()

# 1) util_poll: volta a dirty=1
a=s.index("        w->util_child = -1; w->util_child_kind = 0;\n        /* Processos/Estado")
b=s.index("        /* Loop automatico desde o lancar pelo dock:",a)
s=s[:a]+"        w->util_child = -1; w->util_child_kind = 0; dirty = 1;\n"+s[b:]

# 2) relogio: volta a dirty=1
assert s.count("            partial_taskbar = 1;   /* so a barra: redesenho parcial */")==1
s=s.replace("            partial_taskbar = 1;   /* so a barra: redesenho parcial */","            dirty = 1;")

# 3) ciclo: remove os clears parciais
assert s.count("            dirty = 0;\n            partial_window = -1;\n            partial_taskbar = 0;\n")==1
s=s.replace("            dirty = 0;\n            partial_window = -1;\n            partial_taskbar = 0;\n","            dirty = 0;\n")

# 4) remove o ramo else-if parcial
a=s.index("        /*\n         * Redesenho parcial (2026-12-15): quando so a barra (relogio) ou so")
b=s.index("        /*\n         * Sem entrada nenhuma a interface continua viva: espera-se o",a)
s=s[:a]+"\n"+s[b:]

# 5) remove flush_framebuffer_region
a=s.index("/*\n * Flush parcial (2026-12-15):")
b=s.index("/*\n * Registo do arranque:",a)
s=s[:a]+s[b:]

# 6) declaracoes: remove as flags parciais
a=s.index("static int dirty = 1;\n/* Redesenho parcial (2026-12-15):")
b=s.index("static int input_failed;",a)
s=s[:a]+"static int dirty = 1;\n"+s[b:]

# 7) desfaz a extraccao de draw_taskbar (repoe o codigo inline em draw_desktop)
fs=s.index("/*\n * Barra de tarefas (topo do ecra):")
fe=s.index("static void draw_desktop(void)",fs)
func=s[fs:fe]
bs=func.index("static void draw_taskbar(void)\n{\n")+len("static void draw_taskbar(void)\n{\n")
be=func.rindex("\n}\n\n")
body=func[bs:be]
s=s[:fs]+s[fe:]
assert s.count("    draw_taskbar();\n\n")==1
s=s.replace("    draw_taskbar();\n\n",body+"\n\n")

for m in ["partial_window","partial_taskbar","flush_framebuffer_region","draw_taskbar"]:
    assert m not in s, "restou: "+m
io.open(P,'w',encoding='utf-8',errors='surrogateescape',newline='').write(s)
print("REVERT OK: redesenho parcial removido; Shell CMD:",s.count("Shell CMD"),
      "| F12 panico:",s.count("F12 panico"))
