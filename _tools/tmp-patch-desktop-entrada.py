#!/usr/bin/env python3
"""PRINCIPIO DA INTERFACE: a entrada e importante, nunca bloqueante.

O teclado e o rato sao o que permite navegar a interface -- por isso sao
importantes -- mas a interface NAO PODE depender deles para existir. Este
patch tira o unico bloqueio que existia:

  * /dev/kbdmux sem abrir fazia open_input_devices() devolver -1;
  * wait_for_desktop_devices() repetia a tentativa 300x (sleep(1) = 300 s) e
    depois desistia -> o desktop saia e a interface ficava preta. Era esse o
    "trava aos 300" relatado no HP, e acontece exactamente quando o usbd toma
    as portas ao BIOS (a emulacao PS/2 morre e o kbdmux/mousemux nao abrem).

Depois deste patch:
  * o framebuffer e o unico dispositivo essencial;
  * a entrada e tentada, nunca esperada, e o ciclo principal volta a tentar
    a cada 5 s (try_reopen_input_devices()), sem reiniciar o desktop.

Uso: python3 _tools/tmp-patch-desktop-entrada.py <girotron_desktop.c>
"""
import sys

PATH = sys.argv[1]
EDITS = []

EDITS.append((
    "declarar keyboard_open_error/input_retry",
    "static int mouse_open_error;\n",
    "static int mouse_open_error;\n"
    "static int keyboard_open_error;\n"
    "static time_t input_retry_last;\n",
))

EDITS.append((
    "kbdmux deixa de ser fatal",
    "static int open_input_devices(void)\n"
    "{\n"
    "    keyboard_fd = open(\"/dev/kbdmux\", O_RDONLY | O_NONBLOCK);\n"
    "    if (keyboard_fd < 0) {\n"
    "        int error = errno;\n"
    "        fprintf(stderr, \"GiroTron Desktop: open /dev/kbdmux falhou \"\n"
    "            \"(errno %d: %s)\\n\", error, strerror(error));\n"
    "        errno = error;\n"
    "        return -1;\n"
    "    }\n",
    "static int open_input_devices(void)\n"
    "{\n"
    "    keyboard_fd = open(\"/dev/kbdmux\", O_RDONLY | O_NONBLOCK);\n"
    "    if (keyboard_fd < 0) {\n"
    "        keyboard_open_error = errno;\n"
    "        /*\n"
    "         * PRINCIPIO DA INTERFACE: o teclado e o rato sao importantes\n"
    "         * para a navegacao, mas NUNCA bloqueiam a interface.\n"
    "         *\n"
    "         * Antes, sem /dev/kbdmux o desktop nao abria: o\n"
    "         * wait_for_desktop_devices() repetia a tentativa 300x (300 s)\n"
    "         * com sleep(1) e depois desistia -- a interface ficava preta e\n"
    "         * o sistema parecia travado. O pior caso e exactamente quando\n"
    "         * o usbd toma as portas ao BIOS: a emulacao PS/2 morre e o\n"
    "         * kbdmux/mousemux podem nao abrir durante o arranque. O\n"
    "         * desktop tem de aparecer na mesma e voltar a tentar a entrada\n"
    "         * mais tarde (try_reopen_input_devices()), sem reiniciar.\n"
    "         */\n"
    "        fprintf(stderr, \"GiroTron Desktop: open /dev/kbdmux falhou \"\n"
    "            \"(errno %d: %s); a interface abre na mesma, sem teclado\\n\",\n"
    "            keyboard_open_error, strerror(keyboard_open_error));\n"
    "        desktop_boot_log(\"entrada ausente: /dev/kbdmux indisponivel \"\n"
    "            \"(errno %d: %s); interface a arrancar sem entrada; volta a \"\n"
    "            \"tentar no ciclo\", keyboard_open_error,\n"
    "            strerror(keyboard_open_error));\n"
    "        keyboard_fd = -1;\n"
    "        keyboard_open_error = 0;\n"
    "        return 0;\n"
    "    }\n"
    "    keyboard_open_error = 0;\n",
))

EDITS.append((
    "entrada nao bloqueia o arranque",
    "static int wait_for_desktop_devices(void)\n"
    "{\n"
    "    int attempt;\n"
    "    int last_error = ENXIO;\n"
    "\n"
    "    for (attempt = 0; attempt < 300; attempt++) {\n"
    "        if (open_framebuffer() == 0) {\n"
    "            if (screen_width < 480 || screen_height < 320) {\n"
    "                fprintf(stderr, \"GiroTron Desktop: resolucao minima 480x320.\\n\");\n"
    "                close_framebuffer();\n"
    "                errno = EINVAL;\n"
    "                return -1;\n"
    "            }\n"
    "            if (open_input_devices() == 0)\n"
    "                return 0;\n"
    "            last_error = errno;\n"
    "            close_input_devices();\n"
    "            close_framebuffer();\n"
    "        } else {\n"
    "            last_error = errno;\n"
    "            close_framebuffer();\n"
    "        }\n"
    "        if (attempt % 10 == 0) {\n"
    "            fprintf(stderr, \"GiroTron Desktop: aguardando framebuffer/\"\n"
    "                \"entrada (tentativa %d/300, errno %d: %s)\\n\",\n"
    "                attempt + 1, last_error, strerror(last_error));\n"
    "            desktop_boot_log(\"aguardando framebuffer e entrada (rato incluido): tentativa %d/300, errno %d: %s\", attempt + 1, last_error, strerror(last_error));\n"
    "        }\n"
    "        sleep(1);\n"
    "    }\n"
    "    errno = last_error;\n"
    "    fprintf(stderr, \"GiroTron Desktop: framebuffer/entrada indisponivel \"\n"
    "        \"apos 300 tentativas (errno %d: %s)\\n\",\n"
    "        last_error, strerror(last_error));\n"
    "    return -1;\n"
    "}\n",
    "/*\n"
    " * PRINCIPIO DA INTERFACE: so o framebuffer e essencial.\n"
    " *\n"
    " * O laco continua a ser o do framebuffer (300 tentativas = 300 s, porque o\n"
    " * servico de framebuffer pode demorar a subir), mas a entrada deixou de\n"
    " * fazer parte da condicao: e tentada uma vez e, se nao abrir, a interface\n"
    " * sai na mesma. O ciclo principal chama try_reopen_input_devices() a cada\n"
    " * 5 s, pelo que o teclado/rato voltam assim que aparecerem -- sem\n"
    " * reiniciar o desktop e sem nunca deixar o utilizador sem interface.\n"
    " */\n"
    "static int wait_for_desktop_devices(void)\n"
    "{\n"
    "    int attempt;\n"
    "    int last_error = ENXIO;\n"
    "\n"
    "    for (attempt = 0; attempt < 300; attempt++) {\n"
    "        if (open_framebuffer() != 0) {\n"
    "            last_error = errno;\n"
    "            close_framebuffer();\n"
    "            if (attempt % 10 == 0) {\n"
    "                fprintf(stderr, \"GiroTron Desktop: aguardando \"\n"
    "                    \"framebuffer (tentativa %d/300, errno %d: %s)\\n\",\n"
    "                    attempt + 1, last_error, strerror(last_error));\n"
    "                desktop_boot_log(\"aguardando framebuffer: tentativa \"\n"
    "                    \"%d/300, errno %d: %s\", attempt + 1, last_error,\n"
    "                    strerror(last_error));\n"
    "            }\n"
    "            sleep(1);\n"
    "            continue;\n"
    "        }\n"
    "        if (screen_width < 480 || screen_height < 320) {\n"
    "            fprintf(stderr, \"GiroTron Desktop: resolucao minima 480x320.\\n\");\n"
    "            close_framebuffer();\n"
    "            errno = EINVAL;\n"
    "            return -1;\n"
    "        }\n"
    "        /*\n"
    "         * Framebuffer pronto: a interface pode sair. A entrada e tentada\n"
    "         * agora (besta esforco) e volta a ser tentada no ciclo; nunca\n"
    "         * bloqueia nem faz desistir o desktop.\n"
    "         */\n"
    "        (void)open_input_devices();\n"
    "        desktop_boot_log(\"interface a arrancar com framebuffer pronto; \"\n"
    "            \"entrada teclado=%s rato=%s (importante, nunca bloqueante)\",\n"
    "            keyboard_fd >= 0 ? \"aberto\" : \"indisponivel\",\n"
    "            mouse_fd >= 0 ? \"aberto\" : \"indisponivel\");\n"
    "        return 0;\n"
    "    }\n"
    "    errno = last_error;\n"
    "    fprintf(stderr, \"GiroTron Desktop: framebuffer indisponivel \"\n"
    "        \"apos 300 tentativas (errno %d: %s)\\n\",\n"
    "        last_error, strerror(last_error));\n"
    "    return -1;\n"
    "}\n"
    "\n"
    "/*\n"
    " * Reabre so os dispositivos de entrada que faltam, sem tocar nos que ja\n"
    " * estao abertos (o desktop perde os eventos se fechar e reabrir um fd que\n"
    " * esta bom). E o que devolve o teclado/rato a interface sem reiniciar.\n"
    " */\n"
    "static void try_reopen_input_devices(void)\n"
    "{\n"
    "    if (keyboard_fd < 0) {\n"
    "        keyboard_fd = open(\"/dev/kbdmux\", O_RDONLY | O_NONBLOCK);\n"
    "        if (keyboard_fd >= 0) {\n"
    "            keyboard_open_error = 0;\n"
    "            desktop_boot_log(\"entrada: /dev/kbdmux abriu mais tarde \"\n"
    "                \"(fd %d); teclado de volta sem reiniciar\", keyboard_fd);\n"
    "            dirty = 1;\n"
    "        }\n"
    "    }\n"
    "    if (mouse_fd < 0) {\n"
    "        mouse_fd = open(\"/dev/mousemux\", O_RDONLY | O_NONBLOCK);\n"
    "        if (mouse_fd >= 0) {\n"
    "            mouse_open_error = 0;\n"
    "            desktop_boot_log(\"entrada: /dev/mousemux abriu mais tarde \"\n"
    "                \"(fd %d); rato de volta sem reiniciar\", mouse_fd);\n"
    "            dirty = 1;\n"
    "        }\n"
    "    }\n"
    "}\n",
))

EDITS.append((
    "select sem entrada nenhuma",
    "        FD_ZERO(&read_set);\n"
    "        FD_SET(keyboard_fd, &read_set);\n"
    "        max_fd = keyboard_fd;\n"
    "        if (mouse_fd >= 0) {\n"
    "            FD_SET(mouse_fd, &read_set);\n"
    "            if (mouse_fd > max_fd)\n"
    "                max_fd = mouse_fd;\n"
    "        }\n"
    "        timeout.tv_sec = 0;\n"
    "        timeout.tv_usec = 50000;\n"
    "        ready = select(max_fd + 1, &read_set, NULL, NULL, &timeout);\n",
    "        /*\n"
    "         * Sem entrada nenhuma a interface continua viva: espera-se o\n"
    "         * mesmo intervalo e volta-se a tentar abrir a entrada. O\n"
    "         * framebuffer e o relogio da barra continuam a marcar dirty,\n"
    "         * pelo que o ecra nao congela.\n"
    "         */\n"
    "        if ((keyboard_fd < 0 || mouse_fd < 0) &&\n"
    "                (time(NULL) - input_retry_last) >= 5) {\n"
    "            input_retry_last = time(NULL);\n"
    "            try_reopen_input_devices();\n"
    "        }\n"
    "        FD_ZERO(&read_set);\n"
    "        max_fd = -1;\n"
    "        if (keyboard_fd >= 0) {\n"
    "            FD_SET(keyboard_fd, &read_set);\n"
    "            max_fd = keyboard_fd;\n"
    "        }\n"
    "        if (mouse_fd >= 0) {\n"
    "            FD_SET(mouse_fd, &read_set);\n"
    "            if (mouse_fd > max_fd)\n"
    "                max_fd = mouse_fd;\n"
    "        }\n"
    "        timeout.tv_sec = 0;\n"
    "        timeout.tv_usec = 50000;\n"
    "        if (max_fd < 0) {\n"
    "            (void)select(0, NULL, NULL, NULL, &timeout);\n"
    "            continue;\n"
    "        }\n"
    "        ready = select(max_fd + 1, &read_set, NULL, NULL, &timeout);\n",
))

EDITS.append((
    "ler o teclado so se estiver aberto",
    "        if (FD_ISSET(keyboard_fd, &read_set)) {\n",
    "        if (keyboard_fd >= 0 && FD_ISSET(keyboard_fd, &read_set)) {\n",
))

EDITS.append((
    "a entrada nunca fecha a interface",
    "        if (input_failed)\n"
    "            running = 0;\n",
    "        /*\n"
    "         * PRINCIPIO DA INTERFACE: a perda da entrada nunca fecha o\n"
    "         * desktop (antes um input_failed punha running=0 e a interface\n"
    "         * desaparecia com o ecra ainda desenhado). Fica no registo e o\n"
    "         * ciclo trata de reabrir a entrada.\n"
    "         */\n"
    "        if (input_failed) {\n"
    "            if ((time(NULL) - input_retry_last) >= 5) {\n"
    "                input_retry_last = time(NULL);\n"
    "                desktop_boot_log(\"entrada degradada: o desktop \"\n"
    "                    \"continua; a reabrir teclado=%s rato=%s\",\n"
    "                    keyboard_fd >= 0 ? \"ok\" : \"ausente\",\n"
    "                    mouse_fd >= 0 ? \"ok\" : \"ausente\");\n"
    "                try_reopen_input_devices();\n"
    "            }\n"
    "        }\n",
))

source = open(PATH, "r", encoding="utf-8", errors="surrogateescape").read()
for label, old, new in EDITS:
    if new in source:
        print("ja aplicado: %s" % label)
        continue
    if source.count(old) != 1:
        raise SystemExit("FALHA %s: %d ocorrencias" % (label, source.count(old)))
    source = source.replace(old, new, 1)
    print("aplicado: %s" % label)

open(PATH, "w", encoding="utf-8", errors="surrogateescape").write(source)
print("ok: %s" % PATH)
