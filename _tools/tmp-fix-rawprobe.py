#!/usr/bin/env python3
"""girotron_rawprobe_rc.sh: ficheiro primeiro, terminal nunca requisito.

Regra do projeto (PROCEDIMENTO-GERAL.md, R1/R2): cada componente escreve o seu
diagnostico num ficheiro proprio em /var/run e nada depende de /dev/tty00.
"""
import io
import sys

PATH = ('/mnt/c/Users/Windows/Downloads/projetos/girotron-minix/'
        'minix/releasetools/girotron_rawprobe_rc.sh')

OLD_HEAD = '''log=/var/run/girotron-rawprobe.log
lock=/var/run/girotron-rawprobe.lock
printf '%s\\n' "RAW_TEST: running standalone raw probe after system startup" \\
    >/dev/tty00
'''

NEW_HEAD = '''log=/var/run/girotron-rawprobe.log
lock=/var/run/girotron-rawprobe.lock
if ! : >"$log" 2>/dev/null; then
    printf '%s\\n' "RAW_TEST: cannot create $log" >&2
    exit 1
fi
printf '%s\\n' "RAW_TEST: running standalone raw probe after system startup" \\
    >>"$log"
'''

OLD_LOCK = '''if ! /bin/mkdir "$lock" 2>/dev/null; then
    printf '%s\\n' "RAW_TEST: another probe invocation holds the lock" \\
        >/dev/tty00
    exit 0
fi
trap '/bin/rmdir "$lock" 2>/dev/null || :' 0
if ! : >"$log"; then
    printf '%s\\n' "RAW_TEST: cannot create $log" >/dev/tty00
    exit 1
fi
'''

NEW_LOCK = '''if ! /bin/mkdir "$lock" 2>/dev/null; then
    printf '%s\\n' "RAW_TEST: another probe invocation holds the lock" \\
        >>"$log"
    exit 0
fi
trap '/bin/rmdir "$lock" 2>/dev/null || :' 0
'''


def main():
    with io.open(PATH, encoding='utf-8', newline='') as handle:
        src = handle.read()
    before = src
    if OLD_HEAD in src:
        src = src.replace(OLD_HEAD, NEW_HEAD)
    else:
        print('WARN: cabecalho nao encontrado')
    if OLD_LOCK in src:
        src = src.replace(OLD_LOCK, NEW_LOCK)
    else:
        print('WARN: bloco do lock nao encontrado')
    # dumps para o terminal: o ficheiro ja tem tudo
    src = src.replace('    cat "$log" >/dev/tty00\n', '')
    src = src.replace('cat "$log" >/dev/tty00\n', '')
    # mensagens finais passam a ir para o ficheiro
    src = src.replace('        "\\n" >/dev/tty00', '        "\\n" >>"$log"')
    src = src.replace('    >/dev/tty00\n', '    >>"$log"\n')
    src = src.replace('"$read_status" >/dev/tty00', '"$read_status" >>"$log"')
    src = src.replace("'RAW_TEST: exit=%d\\n' \"$probe_status\" >/dev/tty00",
                      "'RAW_TEST: exit=%d\\n' \"$probe_status\" >>\"$log\"")
    if src != before:
        with io.open(PATH, 'w', encoding='utf-8', newline='') as handle:
            handle.write(src)
        print('EDITED %s' % PATH)
    else:
        print('NO CHANGE %s' % PATH)
    return 0


if __name__ == '__main__':
    sys.exit(main())