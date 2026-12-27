#!/bin/sh
# Parent owns wait(2), so even an abnormal exit leaves an observable status.
# Optional command arguments are used by the host regression test.
log=${GIROTRON_DEVMAND_LOG:-/var/run/devmand-debug.log}
status=${GIROTRON_DEVMAND_STATUS:-/var/run/girotron-devmand.status}
#
# LENTIDAO (2026-12-20): no PC real o /var/run/devmand-debug.log chegou a
# 41 MB em ~2 minutos. O devmand corre com --verbose e escreve uma linha por
# cada evento (handle_event); o MFS do MINIX e' um servidor unico, por isso
# essa escrita continua compete com a montagem das particoes do HD logo depois
# da interface aparecer (a sonda mostrou o log a crescer a cada segundo).
# Agora:
#   - o verbose passa a ser OPCIONAL (GIROTRON_DEVMAND_VERBOSE=1) e o modo
#     normal so' registra erro/aviso, que e' o que a sonda precisa;
#   - o registo roda para .1 quando ja' passa de 1 MiB (tecto de RAM).
# A rotacao corre ANTES do `exec >>"$log"`: depois disso o descritor aponta
# para o ficheiro antigo e o `mv` deixaria o registo novo sem ficheiro.
devmand_verbose=${GIROTRON_DEVMAND_VERBOSE:-0}
if [ -f "$log" ]; then
    devmand_log_bytes=$(/usr/bin/wc -c <"$log" 2>/dev/null) || \
        devmand_log_bytes=0
    [ -n "$devmand_log_bytes" ] || devmand_log_bytes=0
    if [ "$devmand_log_bytes" -gt 1048576 ]; then
        mv -f "$log" "$log.1" 2>/dev/null || :
    fi
fi
exec >>"$log" 2>&1
#
# Escrita do estado (2026-12-18). A sonda mostrou, no fim do registo:
#   /etc/girotron-devmand-run: cannot create /var/run/girotron-devmand.status:
#   is a directory
# O superviso ja' tinha escrito "EXECUTANDO pid=60" (a sonda leu esse texto),
# mas entre essa escrita e o fim do devmand o caminho passou a ser um
# diretorio e o "TERMINOU" perdeu-se -- o estado ficava preso em EXECUTANDO
# para sempre. Agora escreve-se por ficheiro temporario + rename (muda de uma
# vez so') e, se o caminho for um diretorio, e' removido e registado.
write_status()
{
    s_value=$1
    if [ -d "$status" ]; then
        echo "aviso: $status e' um diretorio (nao um ficheiro); a remover"
        rmdir "$status" 2>/dev/null || rm -rf "$status" 2>/dev/null || :
    fi
    s_tmp="${status}.tmp.$$"
    if printf '%s\n' "$s_value" >"$s_tmp" 2>/dev/null &&
            mv -f "$s_tmp" "$status" 2>/dev/null; then
        return 0
    fi
    rm -f "$s_tmp" 2>/dev/null || :
    echo "aviso: nao foi possivel publicar $status"
    return 1
}
echo "devmand supervisor: starting"
write_status "A-INICIAR"
if [ "$#" -eq 0 ]; then
    set -- /usr/bin/devmand --verbose="$devmand_verbose" \
        -d /etc/devmand -d /usr/pkg/etc/devmand
fi
"$@" &
child=$!
write_status "EXECUTANDO pid=$child"
if wait "$child"; then
    result=0
else
    result=$?
fi
echo "devmand supervisor: pid=$child exit=$result"
write_status "TERMINOU pid=$child exit=$result"
exit "$result"