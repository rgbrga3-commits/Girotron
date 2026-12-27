#!/usr/bin/env python3
# tmp-pr-b.py - (B) flush_framebuffer_region + relogio parcial + ramos no ciclo
import io
P='/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/minix/commands/girotron/girotron_desktop.c'
s=io.open(P,encoding='utf-8',errors='surrogateescape').read(); o=s
def rep(old,new,n=1):
    global s
    c=s.count(old); assert c==n, "esperava %d, encontrei %d: %r"%(n,c,old[:70])
    s=s.replace(old,new)
# 3) flush_framebuffer_region
FFR = (
"/*\n"
" * Flush parcial (2026-12-15): escreve no framebuffer SO as linhas do\n"
" * rectangulo (x, y, w, h), convertendo-as do backbuffer. E o que permite\n"
" * actualizar o relogio ou a janela de processos sem reescrever o ecra todo\n"
" * (que era a origem das piscadelas/instabilidade).\n"
" */\n"
"static int flush_framebuffer_region(int x, int y, int w, int h)\n"
"{\n"
"    int row;\n"
"    int bpp = (int)(framebuffer_bits_per_pixel / 8U);\n"
"    if (bpp <= 0)\n"
"        bpp = 4;\n"
"    if (x < 0) { w += x; x = 0; }\n"
"    if (y < 0) { h += y; y = 0; }\n"
"    if (x + w > (int)screen_width)\n"
"        w = (int)screen_width - x;\n"
"    if (y + h > (int)screen_height)\n"
"        h = (int)screen_height - y;\n"
"    if (w <= 0 || h <= 0)\n"
"        return 0;\n"
"    for (row = 0; row < h; row++) {\n"
"        int r = y + row;\n"
"        const uint32_t *source = (const uint32_t *)\n"
"            ((const uint8_t *)pixels + (size_t)r * stride +\n"
"             (size_t)x * sizeof(*source));\n"
"        uint8_t *destination = framebuffer_output +\n"
"            (size_t)r * framebuffer_line_length + (size_t)x * bpp;\n"
"        size_t want = (size_t)w * bpp;\n"
"        size_t written = 0;\n"
"        if (framebuffer_bits_per_pixel == 32) {\n"
"            memcpy(destination, source, want);\n"
"        } else {\n"
"            uint16_t *rgb565 = (uint16_t *)destination;\n"
"            int column;\n"
"            for (column = 0; column < w; column++) {\n"
"                uint32_t color = source[column];\n"
"                rgb565[column] = (uint16_t)(\n"
"                    (((color >> 19) & 0x1f) << 11) |\n"
"                    (((color >> 10) & 0x3f) << 5) |\n"
"                    ((color >> 3) & 0x1f));\n"
"            }\n"
"        }\n"
"        if (lseek(framebuffer_fd,\n"
"                (off_t)((size_t)r * framebuffer_line_length +\n"
"                    (size_t)x * bpp), SEEK_SET) < 0)\n"
"            return -1;\n"
"        while (written < want) {\n"
"            ssize_t result = write(framebuffer_fd, destination + written,\n"
"                want - written);\n"
"            if (result < 0 && errno == EINTR)\n"
"                continue;\n"
"            if (result <= 0) {\n"
"                if (result == 0)\n"
"                    errno = EIO;\n"
"                return -1;\n"
"            }\n"
"            written += (size_t)result;\n"
"        }\n"
"    }\n"
"    return 0;\n"
"}\n\n")
rep("    return 0;\n}\n\n/*\n * Registo do arranque: o mesmo ficheiro que o rc escreve e que a sonda le.",
    "    return 0;\n}\n\n" + FFR +
    "/*\n * Registo do arranque: o mesmo ficheiro que o rc escreve e que a sonda le.")
# 4) relogio parcial
rep("        if (taskbar_clock_tick())\n            dirty = 1;",
    "        if (taskbar_clock_tick())\n"
    "            partial_taskbar = 1;   /* so a barra: redesenho parcial */")
# 5) ciclo: limpar flags no total + ramos parciais
rep("            dirty = 0;\n            if (!ready_notified) {",
    "            dirty = 0;\n            partial_window = -1;\n            partial_taskbar = 0;\n            if (!ready_notified) {")
rep("            if (!dock_usage_loaded) {\n                dock_usage_load();\n                dirty = 1;\n            }\n        }\n\n        /*\n         * Sem entrada nenhuma a interface continua viva: espera-se o",
    "            if (!dock_usage_loaded) {\n                dock_usage_load();\n                dirty = 1;\n            }\n        }\n"
    "        /*\n"
    "         * Redesenho parcial (2026-12-15): quando so a barra (relogio) ou so\n"
    "         * uma janela de utilitario (gestor de processos / estado) mudou, em\n"
    "         * vez de redesenhar e escrever o ecra TODO (dirty=1 -> a janela\n"
    "         * piscava), desenha-se SO essa regiao no backbuffer e escrevem-se SO\n"
    "         * as suas linhas no framebuffer. O resto do ecra nem e tocado.\n"
    "         */\n"
    "        else if (!dirty && (partial_taskbar || partial_window >= 0) &&\n"
    "                !screensaver_on) {\n"
    "            if (partial_taskbar) {\n"
    "                draw_taskbar();\n"
    "                (void)flush_framebuffer_region(0, 0, (int)screen_width, 32);\n"
    "                partial_taskbar = 0;\n"
    "            }\n"
    "            if (partial_window >= 0) {\n"
    "                struct app_window *partial = &windows[partial_window];\n"
    "                if (partial->open && !partial->minimized) {\n"
    "                    draw_window(partial_window);\n"
    "                    (void)flush_framebuffer_region(partial->x - 8,\n"
    "                        partial->y - 8, partial->width + 16,\n"
    "                        partial->height + 16);\n"
    "                }\n"
    "                partial_window = -1;\n"
    "            }\n"
    "        }\n\n"
    "        /*\n         * Sem entrada nenhuma a interface continua viva: espera-se o")
assert s!=o
io.open(P,'w',encoding='utf-8',errors='surrogateescape',newline='').write(s)
print("B OK | flush_framebuffer_region:", s.count("static int flush_framebuffer_region"),
      "| partial_taskbar:", s.count("partial_taskbar"),
      "| else if parcial:", s.count("else if (!dirty && (partial_taskbar"))
