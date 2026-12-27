#!/usr/bin/env python3
"""Remove as escritas em /dev/tty00 e passa tudo a ficheiro.

Regra do projeto (PROCEDIMENTO-GERAL.md): o diagnostico de um servico vai
sempre para um ficheiro proprio em /var/run; o terminal/serie e, no maximo, um
eco que pode falhar sem consequencias. O /dev/tty00 neste hardware responde
errno 5 (EIO) e, quando tem buffer cheio, bloqueia -- foi assim que o usbd
ficou preso dentro do proprio rasto em 2026-11-27.
"""
import io
import re
import sys

EDITS = 0


def load(path):
    with io.open(path, encoding='utf-8', newline='') as handle:
        return handle.read()


def save(path, text):
    global EDITS
    with io.open(path, 'w', encoding='utf-8', newline='') as handle:
        handle.write(text)
    EDITS += 1
    print('EDITED %s' % path)


def usbd_c(path):
    src = load(path)
    before = src
    # 1. a macro do tty deixa de existir
    src = re.sub(r'#define USBD_DIAG_TTY[^\n]*\n', '', src)
    # 2. o bloco "Escrita no terminal ..." + usbd_diag_tty_write()
    start = src.find('/*\n * Escrita no terminal (serial e, no PC, o ecra).')
    if start >= 0:
        func = src.find('static void\nusbd_diag_tty_write(', start)
        end = src.find('\n}\n', func)
        if func > start and end > func:
            src = src[:start] + src[end + 3:]
    # 3. todas as chamadas (incluindo a do aviso de falha)
    src = re.sub(r'[ \t]*usbd_diag_tty_write\([^;]*\);\n', '', src)
    # 4. comentario do usbd_trace que prometia o serial em tempo real
    src = src.replace(
        '\t * O stdout do servico nao chega ao serial na entrada de produto (e, em\n'
        '\t * ficheiro, fica em buffer). O rasto vai por isso direto para\n'
        '\t * /dev/tty00 (serial em tempo real, como sempre) e para\n'
        '\t * /var/run/girotron-hdc.log, que o painel do desktop mostra no ecra.\n',
        '\t * O stdout do servico nao chega ao serial na entrada de produto (e, em\n'
        '\t * ficheiro, fica em buffer). O rasto vai por isso direto para\n'
        '\t * /var/run/girotron-hdc.log, que o painel do desktop mostra no ecra e\n'
        '\t * que a sonda le. Nao ha escrita em /dev/tty00: neste hardware o no\n'
        '\t * responde errno 5 (EIO) e, com o buffer cheio, bloqueia.\n')
    if src != before:
        save(path, src)
    else:
        print('NO CHANGE %s' % path)


def usb_server_c(path):
    src = load(path)
    before = src
    start = src.find('/*\n * Write one dispatch trace line to the boot serial console.')
    func = src.find('static void\nusbd_dispatch_trace(', start)
    end = src.find('\n}\n', func)
    if start < 0 or func < 0 or end < 0:
        print('NO CHANGE %s (marcadores nao encontrados)' % path)
        return
    replacement = '''/*
 * Uma linha do rasto de dispatch: ficheiro proprio e mais nada.
 *
 * O stdout do servico nao esta ligado a serie com o desktop a correr; antes
 * esta funcao escrevia em /dev/tty00, que neste hardware responde errno 5
 * (EIO) e pode bloquear com o buffer cheio. O rasto vai para
 * /var/run/girotron-usb-dispatch.log, que a sonda e o painel leem.
 */
static void
usbd_dispatch_trace(const char *format, ...)
{
\tstatic const char prefix[] = "USBD-DISPATCH: ";
\tstatic const char newline[] = "\\n";
\tchar buffer[160];
\tva_list arguments;
\tint fd;

\tva_start(arguments, format);
\tvsnprintf(buffer, sizeof(buffer), format, arguments);
\tva_end(arguments);

\tfd = open("/var/run/girotron-usb-dispatch.log",
\t\tO_WRONLY | O_APPEND | O_CREAT, 0644);
\tif (fd < 0)
\t\treturn;
\t(void)write(fd, prefix, sizeof(prefix) - 1);
\t(void)write(fd, buffer, strlen(buffer));
\t(void)write(fd, newline, sizeof(newline) - 1);
\t(void)close(fd);
}
'''
    src = src[:start] + replacement + src[end + 3:]
    if src != before:
        save(path, src)
    else:
        print('NO CHANGE %s' % path)


def usb_hid_c(path):
    src = load(path)
    before = src
    # o eco no tty00 dentro de usb_hid_line()
    start = src.find('\tfd = open("/dev/tty00", O_WRONLY);')
    if start >= 0:
        end = src.find('\n}\n', start)
        if end > start:
            src = src[:start] + '\n' + src[end + 1:]
    src = src.replace(
        ' * O tty00 fica como eco quando existe.\n',
        ' * Nao ha eco em /dev/tty00: neste hardware o no responde errno 5 (EIO).\n')
    src = src.replace(
        ' * The xHCI/USBD side already traces through /dev/tty00; do the same here so\n'
        ' * that HID dispatch decisions are visible in the same log.\n',
        ' * The usbd side traces through /var/run/girotron-hdc.log; this file keeps\n'
        ' * the HID decisions (kind, input handshake, delivered events).\n')
    if src != before:
        save(path, src)
    else:
        print('NO CHANGE %s' % path)


def main():
    root = '/mnt/c/Users/Windows/Downloads/projetos/girotron-minix'
    usbd_c(root + '/minix/drivers/usb/usbd/base/usbd.c')
    usb_server_c(root + '/minix/lib/libddekit/src/usb_server.c')
    usb_hid_c(root + '/minix/drivers/usb/usb_hid/usb_hid.c')
    print('EDIT_COUNT=%d' % EDITS)
    return 0


if __name__ == '__main__':
    sys.exit(main())