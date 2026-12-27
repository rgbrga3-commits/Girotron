#!/bin/sh
# Arranque da rede do GiroTron -- corrido DEPOIS do desktop, nunca durante o
# arranque.
#
# Porque aqui e nao no rc: em arranque o RS esta saturado pelos workers do
# USB/HDC (visto no ui11: o `service up /service/e1000` ficava preso e o
# `run_with_timeout` acabava por matar o que nao devia). Depois do desktop o
# sistema esta calmo e o mesmo comando responde em menos de um segundo.
#
# O que faz:
#   1. escolhe o primeiro driver ethernet que responde ao PCI
#   2. escreve /etc/inet.conf com esse driver
#   3. inicia inet uma vez (nao reinicia servicos ja ativos)
#   4. pede endereco ao dhcpd e publica o estado
#   5. sobe o ai_netd (Master/Slave em TCP 8080) quando ha rede
#
# Estado em /var/run/girotron-net.status; registo em /var/run/girotron-net.log.

net_log=/var/run/girotron-net.log
net_status=/var/run/girotron-net.status
net_driver=
net_ip=
# Eco no console serial (2026-12-21): sem isto o log da rede so' existe em
# /var/run/girotron-net.log e, quando o script fica preso ou falha, o operador
# ve' apenas o estado "A-LIGAR" no icone/modal e nao tem onde olhar. A escrita
# e' em background e com tecto (como o boot_status do rc.local): um terminal
# sem leitor nunca pode prender o netinit.
net_console()
{
    # O canal de eco do arranque e' o /dev/tty00 (serie) -- o mesmo que o
    # rc.local usa em terminal_echo; o /dev/console e' o VGA e, com o modo
    # grafico posto (o desktop), ninguem o le.
    [ -w /dev/tty00 ] || return 0
    ( printf 'rede: %s\n' "$*" >/dev/tty00 2>/dev/null ) &
}
# 2026-12-23 (S45): PROGRESSO VISIVEL.  O operador via so' "A-LIGAR" durante
# ~1 minuto sem saber em que passo o netinit estava (ou se estava pendurado).
# Cada passo publica "A-LIGAR <passo>" no /var/run/girotron-net.status (o
# desktop classifica A-LIGAR* como amarelo) e ecoa no serial.  O estado final
# (CONFIGURADO / SEM-IP / ...) continua a ser escrito pelos passos seguintes.
net_progress()
{
    echo "A-LIGAR $*" >"$net_status" 2>/dev/null
    net_console "$*"
}
# Configuracao vinda do modal "CONFIGURAR INTERNET" (modo=dhcp|estatico).
net_cfg_file=/var/run/girotron-netcfg
net_mode=dhcp
net_cfg_ip=
net_cfg_mask=
net_cfg_gw=
if [ -r "$net_cfg_file" ]; then
    net_mode=$(sed -n 's/^MODO=//p' "$net_cfg_file" 2>/dev/null | head -n 1)
    net_cfg_ip=$(sed -n 's/^IP=//p' "$net_cfg_file" 2>/dev/null | head -n 1)
    net_cfg_mask=$(sed -n 's/^MASCARA=//p' "$net_cfg_file" 2>/dev/null | head -n 1)
    net_cfg_gw=$(sed -n 's/^GATEWAY=//p' "$net_cfg_file" 2>/dev/null | head -n 1)
    [ -n "$net_mode" ] || net_mode=dhcp
fi

exec >>"$net_log" 2>&1
#
# POLITICA (2026-12-20): a rede arranca SO' A PEDIDO, nunca na inicializacao.
# O unico caminho autorizado e' o desktop (net_activate, que define
# GIROTRON_NET_REQUEST=1) -- o comando `inet`/`rede` no console, o botao INET
# do modal de drivers e o APLICAR do modal de internet. O caminho de teste sem
# teclado (bloco girotron_net_auto do rc.local) tem de definir
# GIROTRON_NET_TEST=1 a' mao. Sem uma destas marcas, uma chamada automatica
# (ex.: um `girotron_net_auto=yes` esquecido no arranque) e' recusada aqui.
if [ "${GIROTRON_NET_REQUEST:-0}" != "1" ] && \
        [ "${GIROTRON_NET_TEST:-0}" != "1" ]; then
    echo "rede: ativacao automatica RECUSADA (a pedido: inet/rede no console"
    echo "rede: ou o botao INET do modal de drivers)"
    echo "DESATIVADA (a pedido: inet/rede no console)" >"$net_status" 2>/dev/null
    exit 0
fi
# mkdir is atomic: repeated clicks must not run competing service commands.
#
# 2026-12-23 (S45): LOCK OBSOLETO.  Um netinit que morre a meio (SIGKILL, ou
# um `service` que o tecto manda matar) deixava o
# /var/run/girotron-net.lock para tras e, a partir dai', TODOS os `rede`/`inet`
# respondiam "ativacao ja em curso" -- o operador repetia o comando e o estado
# ficava sempre em "A-LIGAR".  O netinit grava agora o seu PID em
# /var/run/girotron-net.pid: se o lock existir e o PID desse lock ja' nao
# existir, o lock e' obsoleto e e' removido aqui.  Sem ficheiro de PID (lock
# de outra origem) mantem-se o comportamento conservador: nao se mexe.
net_lock=/var/run/girotron-net.lock
net_lock_pid=/var/run/girotron-net.pid
if ! mkdir "$net_lock" 2>/dev/null; then
    lock_pid=$(cat "$net_lock_pid" 2>/dev/null)
    case "$lock_pid" in ''|*[!0-9]*) lock_pid= ;; esac
    if [ -n "$lock_pid" ] && ! kill -0 "$lock_pid" 2>/dev/null; then
        echo "lock obsoleto (pid $lock_pid ja' nao existe): removido; a seguir"
        rmdir "$net_lock" 2>/dev/null
        if ! mkdir "$net_lock" 2>/dev/null; then
            echo "ativacao ja em curso (lock novo); consulte $net_log"
            exit 1
        fi
    else
        echo "ativacao ja em curso (ou lock pendente); consulte $net_log"
        exit 1
    fi
fi
echo "$$" >"$net_lock_pid" 2>/dev/null
trap 'rmdir "$net_lock" 2>/dev/null; rm -f "$net_lock_pid" 2>/dev/null' 0
trap 'exit 1' 1 2 15
# GT-S60 (2026-12-27, sonda do HP das 09:19): o netinit MORREU A MEIO SEM
# CORRER O TRAP.  O `sh` que o desktop lancou (pid 829, o mesmo do
# /tmp/girotron-bounded.829) desapareceu do `procs` do vigia entre as 09:17:29
# (ultima linha do girotron-net.log, `derrubar bcm5762: service down ...`) e as
# 09:19:46 -- sem uma linha de erro: e' o SIGSEGV que o VM manda quando um
# pagefault nao pode ser tratado (servers/vm/pagefaults.c, `pagefault not
# handled`), o mesmo EINVAL do VFS que ja' tinha derrubado o `inet` 3 vezes.
# Sem o trap o /var/run/girotron-net.lock FICA PARA TRAS e, a partir dai', o
# net_activate() do desktop (`if (access(lock, F_OK) == 0) return;`) recusa
# TODOS os `rede`/`inet`: o estado fica preso em "A-LIGAR driver ... (2/5)" e o
# operador nao tem como repetir.  Este filho vigia o pid do netinit (o `$$`
# fica numa variavel porque num subshell pode nao ser o do pai): quando ele
# desaparecer sem ter tirado o lock, tira o lock, o pid e publica um estado
# honesto.  Se o netinit sair normalmente o trap ja' apagou o pid e o guardiao
# nao toca em nada (nao pisa um netinit novo nem um SEM-IP/CONFIGURADO).
net_pid=$$
(
    while kill -0 "$net_pid" 2>/dev/null; do sleep 2; done
    if [ "$(cat "$net_lock_pid" 2>/dev/null)" = "$net_pid" ]; then
        rmdir "$net_lock" 2>/dev/null
        rm -f "$net_lock_pid" 2>/dev/null
        # GT-S61 (sonda do HP das 11:18, imagem S60): o netinit TERMINOU em
        # SEM-DRIVER mas o trap nao conseguiu tirar o lock (`rmdir: permission
        # denied`, `cannot create /dev/null: is a directory`) e este guardiao
        # publicava `A-LIGAR? netinit ... morreu sem terminar` -- mentira: o
        # estado final ja' estava escrito.  So' se publica o "A-LIGAR?" quando
        # o estado ainda e' o `A-LIGAR` do inicio (netinit morto a meio).
        st=$(cat "$net_status" 2>/dev/null)
        case "$st" in
        ''|A-LIGAR)
            echo "A-LIGAR? netinit (pid $net_pid) morreu sem terminar; ver $net_log" >"$net_status" 2>/dev/null
            echo "guardiao: netinit (pid $net_pid) morreu sem trap; lock removido ($(date))"
            ;;
        *)
            echo "guardiao: netinit (pid $net_pid) terminou em '$st'; o trap nao tirou o lock (VFS?); lock removido ($(date))"
            ;;
        esac
    fi
) >>"$net_log" 2>&1 &
echo "== rede (pos-desktop): $(date) =="
echo "A-LIGAR" >"$net_status" 2>/dev/null
net_console "a ligar (pedido explicito) - log em /var/run/girotron-net.log"

# Reject invalid input even when the configuration was not written by the UI.
valid_ip()
{
    echo "$1" | awk -F. '
        NF != 4 { exit 1 }
        { for (i = 1; i <= 4; i++)
            if ($i !~ /^[0-9]+$/ || length($i) > 3 || $i + 0 > 255)
                exit 1 }
    '
}
case "$net_mode" in
dhcp) ;;
estatico)
    if ! valid_ip "$net_cfg_ip" ||
            ! valid_ip "${net_cfg_mask:-255.255.255.0}" ||
            { [ -n "$net_cfg_gw" ] && ! valid_ip "$net_cfg_gw"; }; then
        echo "CONFIG-INVALIDA" >"$net_status"
        exit 1
    fi
    ;;
*) echo "CONFIG-INVALIDA modo=$net_mode" >"$net_status"; exit 1 ;;
esac

# Finite wait for service commands. The timer is cancelled immediately when
# the child ends, rather than remaining alive to signal a recycled PID.
#
# 2026-12-21 (S43): o `wait` do shell ficava pendurado para sempre quando o
# `service -c up` ficava bloqueado no IPC do RS e o SIGKILL nao o matava -- era
# o estado "A-LIGAR" eterno que o operador via (o netinit nunca chegava a
# escrever CONFIGURADO/SEM-IP). Agora o tecto e' verificado no proprio shell
# com `kill -0`: ao fim de `limit` segundos o script SEGUE, mesmo que o filho
# nao tenha morrido. `wait` so' e' chamado quando o filho ja' nao existe.
# 2026-12-21 (S43): o `wait` do ash do MINIX NAO devolve o status em `$?`
# (medido no ensaio: `wait "$pid"; echo "status=$?"` imprime `status=` vazio).
# Com `result=$?` o `return "$result"` ficava com uma string vazia, o ash
# respondia "Illegal number" e o driver era dado como falhado com exit=127 --
# TODOS os drivers falhavam e o estado final era PCI-INDISPONIVEL, mesmo com a
# placa e o driver certos. O status passa a ser escrito pelo proprio filho num
# ficheiro: `( "$@" ; echo "$?" > ficheiro ) &`.
bounded_seq=0
bounded()
{
    limit=$1
    shift
    # GT-S61 (sonda do HP das 11:16, imagem S60): o `/tmp/girotron-bounded.902`
    # era um DIRECTORIO (`cannot create /tmp/girotron-bounded.902: is a
    # directory`) -- o `[ -s ]` dava verdadeiro e o `cat` lia o directorio: o
    # `bounded` aceitou como status um valor que nao era o do filho e o `up` do
    # bcm5762 deu exit=0 SEM O DRIVER TER CORRIDO.  Agora o nome leva o numero
    # da chamada (`$$.$bounded_seq`: um ficheiro por chamada, para um subshell
    # atrasado de uma tentativa anterior nao escrever no status desta) e so'
    # conta um ficheiro REGULAR e nao vazio.
    bounded_seq=$((bounded_seq + 1))
    bounded_status=/tmp/girotron-bounded.$$.$bounded_seq
    rm -f "$bounded_status" 2>/dev/null
    ( "$@"; echo "$?" >"$bounded_status" ) &
    command_pid=$!
    elapsed=0
    while [ "$elapsed" -lt "$limit" ]; do
        if [ -f "$bounded_status" ] && [ -s "$bounded_status" ]; then
            break
        fi
        # GT-S50: o filho pode ter morrido SEM conseguir escrever o
        # status -- no HP o VFS recusa com EINVAL a criacao de
        # /tmp/girotron-bounded.<pid> ("cannot create ... error 22", sonda
        # de 2026-12-24 18:46).  Sem isto ficava-se aqui os `limit` segundos
        # todos (8 s por candidato) e o fim mandava SIGKILL a um pid que
        # ja' nao existia.
        if ! kill -0 "$command_pid" 2>/dev/null; then
            sleep 1
            break
        fi
        sleep 1
        elapsed=$((elapsed + 1))
    done
    result=
    if [ -f "$bounded_status" ] && [ -s "$bounded_status" ]; then
        result=$(cat "$bounded_status" 2>/dev/null)
    fi
    rm -f "$bounded_status" 2>/dev/null
    case "$result" in
    ''|*[!0-9]*)
        if kill -0 "$command_pid" 2>/dev/null; then
            # Tecto esgotado: o filho ainda nao escreveu o status. Mata-se e
            # SEGUE-SE -- e' o que impede o estado "A-LIGAR" eterno quando o
            # `service -c up` fica bloqueado no IPC do RS.
            kill -TERM "$command_pid" 2>/dev/null || true
            kill -KILL "$command_pid" 2>/dev/null || true
            result=124
            echo "comando: $* tempo esgotado (${limit}s); a seguir"
        else
            # GT-S50: o filho terminou e o status perdeu-se no VFS
            # (EINVAL).  125 = correu, mas o exit nao chegou.
            result=125
            echo "comando: $* terminou sem status (VFS EINVAL?); sem esperar o tecto"
        fi
        ;;
    *)
        echo "comando: $* exit=$result"
        ;;
    esac
    return "$result"
}

# S48 (2026-12-24): o que os DRIVERS escreveram no /var/log/messages.
#
# O `printf` de um driver de rede vai para o /dev/log -> syslogd ->
# /var/log/messages (provado no S48 com o e1000: "e1000#0: Intel PRO/1000 MT
# Desktop Adapter (8086/100e/00) at 0.2.0" aparece la).  Ate' aqui o netinit
# nunca olhava para esse ficheiro: no HP ficava-se sem saber se o rtl8169 nao
# encontrou a placa ou se a encontrou e ficou preso no init.  Este filtro traz
# para o girotron-net.log (e para a sonda) so' as linhas que dizem respeito a'
# rede:
#   - "rtl8169: ...", "rtl8139: ...", "e1000: ...", "virtio: ..." (o driver)
#   - "SYSTEM: denied request 53" (= SYS_EXIT) e "couldn't exit": o exit() de
#     um servico SEF que o kernel nega -> sef_exit() fica em `for(;;) {}` a
#     queimar CPU ate' o RS mandar SIGKILL (ver libsys/sef.c e
#     commands/service/parse.c: system_tab[] nao conhece EXIT)
#   - "RS: ..." (restarts/kills do RS) e panics
#   - GT-S60 (2026-12-27): `pagefault`, `VM: `, `sem memoria`, `getpwnam`,
#     `Invalid argument` -- o rasto do EINVAL do VFS/VM que na sonda do HP
#     derrubou o `service` (getpwnam), o `/tmp/girotron-bounded.<pid>` e o
#     proprio `sh` do netinit.
mensagens_rede()
{
    # GT-S56 (2026-12-25): no HP o /var/log/messages NAO existia -- o rc.local
    # prendia o /usr/etc/rc antes do `up log -dev /dev/klog` e do
    # `daemonize syslogd`, e este filtro calava-se (`[ -r ] || return 0`).  A
    # sonda mostrava "mensagens dos drivers:" VAZIO e nada dizia se o driver
    # nao achou a placa, se ficou preso ou se nem recebeu o DL_CONF.  Agora
    # diz-se quando o ficheiro falta e o filtro aceita tambem as maiusculas
    # dos drivers ("RTL8169: warning, sys_outw failed") e as linhas do inet.
    if [ ! -r /var/log/messages ]; then
        echo "(sem /var/log/messages: log/syslogd nao arrancaram; ver rasto_driver)"
        return 0
    fi
    /usr/bin/tail -n 120 /var/log/messages 2>/dev/null |
        sed -n -e '/rtl8169/p' -e '/RTL8169/p' -e '/rtl8139/p' -e '/RTL8139/p' \
            -e '/e1000/p' -e '/E1000/p' -e '/virtio/p' -e '/VirtIO/p' \
            -e '/bcm5762/p' -e '/BCM5762/p' \
            -e '/inet:/p' -e '/eth_/p' -e '/denied request/p' \
            -e '/couldn.t exit/p' -e '/RS: /p' -e '/panic/p' \
            -e '/pagefault/p' -e '/VM: /p' -e '/sem memoria/p' \
            -e '/getpwnam/p' -e '/Invalid argument/p' \
            -e '/out of memory/p' -e '/bogus endpoint/p' \
            -e '/handle_memory/p' -e '/anon_pagefault/p' \
            -e '/ENOMEM/p' -e '/VFS/p' |
        /usr/bin/tail -n "${1:-8}"
}

# GT-S58 (2026-12-26): o que o servidor PCI viu e respondeu ao driver.
#
# A sonda do HP de 26-12 mostrou o rtl8169 a dizer `probe: pci_first_dev sem
# dispositivo` mas o rasto do PCI (ultimos 2048 B) nao tinha UM `vid:did` nem
# o ACL com que o PCI respondeu -- so' etapas e slots varridos.  O GT-S58 no
# servidor PCI (pci.c/main.c) grava agora `dev`/`acl`/`first_dev`/`reserve`/
# `bridge_*`; aqui traz-se para o girotron-net.log o essencial: as placas de
# rede (cls 02/), as pontes (cls 06/04), o ACL e as respostas ao driver.
rasto_pci()
{
    if [ -r /var/run/girotron-pci-init.log ]; then
        echo "rasto PCI (/var/run/girotron-pci-init.log):"
        echo "  dispositivos vistos: $(grep -c '^dev ' /var/run/girotron-pci-init.log 2>/dev/null)"
        grep -e 'cls 02/' -e 'cls 06/04' -e '^acl ' -e '^first_dev' \
            -e '^reserve ' -e '^complete_bridge' -e '^bridge_bus0' \
            /var/run/girotron-pci-init.log 2>/dev/null | /usr/bin/tail -n 12
    else
        echo "(sem /var/run/girotron-pci-init.log: o servico pci nao o escreveu)"
    fi
}

# GT-S61: o estado do VFS no fim de uma activacao falhada.
#
# Sonda do HP de 27-12 11:18 (imagem S60): no fim do netinit o `/dev/null` era
# um DIRECTORIO (`cannot create /dev/null: is a directory`), o `rmdir` do trap
# deu `permission denied` e o rasto do PCI dizia `dispositivos vistos: 0`.  E'
# a prova de que o problema NAO e' o driver: o VFS/mfs esta' degradado (o
# EINVAL do VM/VFS que ainda falta explicar).  Este resumo vai para o log e
# para a sonda -- e' a informacao que diz se o sistema esta' sao.
diagnostico_vfs()
{
    echo "diagnostico VFS ($(date)):"
    if [ -c /dev/null ]; then
        echo "  /dev/null: dispositivo de caracteres (ok)"
    elif [ -d /dev/null ]; then
        echo "  /dev/null: DIRECTORIO -- VFS/mfs degradado (o EINVAL do VM/VFS)"
    else
        echo "  /dev/null: ausente ou de outro tipo (VFS/mfs degradado?)"
    fi
    if [ -d /tmp ] && [ -d /var/run ]; then
        echo "  /tmp e /var/run: directorios (ok)"
    else
        echo "  /tmp ou /var/run: NAO sao directorios (VFS/mfs degradado)"
    fi
    echo "  /var/log/messages (so' o que interessa ao VM/VFS):"
    mensagens_rede 10
}

# GT-S56: rasto do PROPRIO driver.  O printf de um driver vai para o /dev/log;
# sem syslogd nao ha /var/log/messages.  O rtl8169 (o Ethernet do HP) passou a
# escrever os marcos em /var/run/girotron-rtl8169.log (GT-S56 no driver), que e'
# RAM e por isso fica na sonda.
rasto_driver()
{
    # GT-S59: no ensaio qwin-s59e (QEMU) o bcm5762 escreveu os marcos por
    # printf (-> /var/log/messages) e o /var/run/girotron-bcm5762.log NAO
    # apareceu (open recusado).  Por isso ha' tres sitios a olhar, por esta
    # ordem: /var/run (o normal), /tmp (a alternativa do driver) e as
    # ultimas linhas "bcm5762" do /var/log/messages.
    if [ -r /var/run/girotron-bcm5762.log ]; then
        echo "rasto do driver bcm5762 (/var/run/girotron-bcm5762.log):"
        /usr/bin/tail -n 12 /var/run/girotron-bcm5762.log
    elif [ -r /tmp/girotron-bcm5762.log ]; then
        echo "rasto do driver bcm5762 (/tmp/girotron-bcm5762.log):"
        /usr/bin/tail -n 12 /tmp/girotron-bcm5762.log
    elif [ -r /var/log/messages ]; then
        echo "rasto do driver bcm5762 (ultimas linhas em /var/log/messages):"
        /usr/bin/tail -n 400 /var/log/messages 2>/dev/null |
            grep 'bcm5762' | /usr/bin/tail -n 14
        echo "(sem /var/run/girotron-bcm5762.log nem /tmp/: ver o errno do open acima)"
    else
        echo "(sem rasto do bcm5762: sem /var/run, /tmp e /var/log/messages)"
    fi
    if [ -r /var/run/girotron-rtl8169.log ]; then
        echo "rasto do driver rtl8169 (/var/run/girotron-rtl8169.log):"
        /usr/bin/tail -n 12 /var/run/girotron-rtl8169.log
    else
        echo "(sem /var/run/girotron-rtl8169.log: o driver rtl8169 nao chegou a correr)"
    fi
    rasto_pci
}

# GT-S56: garantir o minimo de registo ANTES de testar os drivers.  Corresponde
# ao que o /usr/etc/rc faz (`up log -dev /dev/klog` + `daemonize syslogd`) e
# que no HP nao acontecia porque o rc.local estava preso no worker do boot-log
# USB.  Se ja' houver /var/log/messages nao se toca em nada.
repor_log()
{
    if [ -r /var/log/messages ]; then
        echo "log/syslogd presente (/var/log/messages legivel)"
        return 0
    fi
    echo "sem /var/log/messages: a tentar subir o driver log + syslogd"
    [ -d /var/log ] || /bin/mkdir -p /var/log 2>/dev/null
    if [ -x /service/log ]; then
        bounded 4 /bin/service up /service/log -dev /dev/klog >/dev/null 2>&1 || :
    fi
    if [ -x /usr/bin/syslogd ]; then
        /usr/bin/syslogd >/dev/null 2>&1 &
        sleep 1
    fi
    if [ -r /var/log/messages ]; then
        echo "log/syslogd repostos (/var/log/messages legivel)"
    else
        echo "log/syslogd AUSENTES: sem /var/log/messages (usar rasto_driver)"
    fi
    return 0
}

# GT-S61: o `service` sai com 0 mesmo quando NAO lancou nada.
#
# Sonda do HP de 27-12 11:16 (imagem S60):
#   up bcm5762: /bin/service up /service/bcm5762 -label bcm5762_0 ...
#   driver bcm5762: exit=0
#   service(bcm5762) disse:
#   "/usr/pkg/etc/system.conf.d/bcm5762", line 1: parse error at ''
#   /etc/girotron-netinit: cannot create /tmp/girotron-bounded.902: is a directory
#   driver=bcm5762 anunciou-se (exit=0)
# ... mas o driver NUNCA correu: o rasto /var/run/girotron-bcm5762.log ficou
# VAZIO e o servidor PCI nao tem ACL do `bcm5762_0` (rasto do PCI da sonda:
# so' rtl8169_0, e1000_0, rtl8139_0, virtio_net_0).  O `inet` subiu apontado a
# um driver que nao existia e o `hostaddr` ficou pendurado no NWIOGETHSTAT:
#   DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
#
# A mensagem vem do libc do MINIX (`lib/libc/gen/configfile.c`): o `fopen` do
# ficheiro de config falha com EINVAL (o EINVAL do VFS) ou o `getc` le lixo ->
# `"<ficheiro>", line 1: <strerror>` / `parse error at '<c>'` -> exit(1).  O
# mesmo para `/bin/service: couldn't get stat binary` (S50) e
# `service: fatal error: no passwd file entry for 'service'` (S60).
#
# `service_falou_no_log <ficheiro>` diz se a saida capturada do `service` traz
# uma dessas marcas.  Usa-se no `try_driver` e no `inet_apontar`: nesses casos
# o exit (mesmo 0) NAO conta como sucesso.
service_falou_no_log()
{
    [ -s "$1" ] || return 1
    grep -q -e 'parse error' -e 'Invalid argument' -e 'no passwd' \
        -e 'not found in' -e "couldn't get stat" -e 'is a directory' \
        "$1" 2>/dev/null
}

# GT-S61: o driver arrancou MESMO?
#
# O rtl8169 e o bcm5762 escrevem o proprio rasto em /var/run/girotron-<drv>.log
# e a 3.a linha e' `init: anunciado (drv.net.<label>)` (GT-S56/S59).  O
# `preparar_rasto <cand>` TRUNCA esse ficheiro (como root, antes do `service
# up`), logo a marca so' pode vir desta tentativa.  O e1000, o rtl8139 e o
# virtio_net nao escrevem rasto: deles nao se pode exigir nada (o DL_CONF
# decide, como antes).
driver_tem_rasto()
{
    case "$1" in
    rtl8169|bcm5762) ;;
    *) return 0 ;;
    esac
    [ -r "/var/run/girotron-$1.log" ] || return 1
    grep -q 'anunciado' "/var/run/girotron-$1.log" 2>/dev/null
}

# Sobe um driver de rede e diz se ficou ACTIVO.
#
# 2026-12-21 (S43): 0 e 16 (servico ja' a correr) sao sucesso; **215 NAO e'**.
# "specified endpoint is not alive" e' o codigo que o RS devolve quando o
# servico morreu -- e' exactamente o caso de um driver que nao encontrou a
# placa. Aceitar 215 como sucesso fazia o script escolher o rtl8169 num QEMU
# com e1000: o inet subia apontado a um driver morto, o `ifconfig` dava 244 e
# o estado final era SEM-IP (o operador via o icone amarelo para sempre).
try_driver()
{
    cand=$1
    # S47 (2026-12-24): um candidato sem binario TEM de aparecer no log.  No HP
    # (sonda de 2026-12-24 01:03) o rtl8169 nao deixou UMA linha entre
    # "a testar /service/rtl8169" e o candidato seguinte; este eco e o "up"
    # abaixo garantem que nenhum caminho de try_driver fica mudo.
    if [ ! -x "/service/$cand" ]; then
        echo "candidato $cand: /service/$cand nao existe ou nao e' executavel"
        return 1
    fi
    # O LABEL (S46) -- era ISTO que faltava para o DL_CONF existir:
    #   - o /etc/inet.conf define `eth0 <driver> <instancia>` e o inet calcula
    #     o ec_label "<driver>_<instancia>"
    #     (net/inet/inet_config.c: sprintf(ecp->ec_label, "%s_%s", buf, word));
    #   - o inet so' envia o DL_CONF quando o DS lhe diz que arrancou um
    #     servico com esse label (net/inet/inet.c: ds_event ->
    #     eth_check_driver(label) -> eth_restart -> DL_CONF; mnx_eth.c compara
    #     strcmp(ecp->ec_label, label) e manda o DL_CONF);
    #   - sem `-label`, `service -c up /service/e1000` regista o label "e1000",
    #     que NUNCA casa com o "e1000_0" do inet.conf -> o DL_CONF nunca era
    #     enviado, o driver ficava em netdriver_receive e o estado acabava em
    #     `SEM-IP driver=rtl8169` (HP, 2026-12-23) ou `SEM-DRIVER` (QEMU com
    #     e1000 -- foi o que o ensaio mostrou).
    # O /etc/usr/rc do MINIX lanca os drivers exactamente assim:
    #   get_eth_labels -> `up $driver -label $label`  (label = "e1000_0").
    # A configuracao (system.conf.d/e1000) continua a ser lida pelo nome do
    # binario (progname no commands/service/service.c); o -label so' muda o
    # nome do servico no RS/DS.
    # S47 (2026-12-24): sem `-c` (RSS_COPY).
    #   - `-c` pede ao RS uma COPIA EM MEMORIA do binario (RSS_COPY ->
    #     edit_slot -> read_exec(rp)): o RS le o ficheiro inteiro pelo VFS
    #     (servidor unico) antes de lancar o servico.  O `/etc/usr/rc` do MINIX
    #     NAO usa `-c` para os drivers de rede:
    #       up $driver -label $label -args "instance=N" -period 5HZ
    #     e o `up` do /etc/rc e' `service $opt up /service/$service "$@"` com
    #     $opt vazio.  O `-c` era um resto do S43 e so' acrescentava trabalho
    #     ao RS/VFS no momento em que o rato e o teclado ficam lentos.
    #   - `-period 5HZ` vai igual ao upstream (periodo do servico no scheduler).
    #   - O que o `service` disser (erro do parse_config/system.conf, resposta
    #     do RS, "tempo esgotado" do bounded) fica no log: no S46 ia para
    #     /dev/null e no HP so' se via `exit=1` sem explicacao.
    #   - TECTO 12 s (era 4): o `service up` espera pelo "pronto" do driver
    #     (RS_LATEREPLY); o rtl8169 no hardware real (mdio/micro_delay) pode
    #     levar mais do que 4 s.  Se o tecto estourar (124) o driver NAO e'
    #     dado como falhado: o RS ja' o lancou e quem decide e' o DL_CONF.
    # GT-S60 (2026-12-27, sonda do HP das 09:17): o `service` TAMBEM falha com
    # um EINVAL transitorio do VFS -- `service: fatal error: no passwd file
    # entry for 'service'` (o getpwnam("/etc/passwd") do do_config,
    # commands/service/parse.c:1082), exit=1, SEM lancar nada -- e o driver
    # ficava dado como falhado sem nunca ter corrido (sonda: `up bcm5762`
    # exit=1 na 1.a tentativa e exit=0 com `-c` na 2.a, um segundo depois).
    # O mesmo EINVAL atinge `/tmp/girotron-bounded.<pid>` (`cannot create ...
    # error 22`) e o `inet` (ver inet_apontar).  Logo: ate' 4 tentativas (a
    # 1.a sem `-c`, as outras com RSS_COPY), 1 s entre elas e o tecto de 12 s
    # POR tentativa.  Depressa (0/16 = ok, 124 = tecto, 125 = status perdido)
    # sai-se logo: repetir esses nao acrescenta nada.
    svc_log=/tmp/girotron-service.$$
    # GT-S61: `-config` le' UM ficheiro so'.  Sem isto o `service` tenta
    # `/usr/pkg/etc/system.conf.d/<label>` (NAO existe nesta RAM-root) e so'
    # depois `/etc/system.conf.d/<label>`: cada `fopen` e' um caminho no VFS
    # que pode levar o EINVAL.  So' se usa quando o ficheiro existe mesmo.
    cfg_opt=
    if [ -r "/etc/system.conf.d/$cand" ]; then
        cfg_opt="-config /etc/system.conf.d/$cand"
    fi
    up_tent=1
    while [ "$up_tent" -le 4 ]; do
        rm -f "$svc_log" 2>/dev/null
        if [ "$up_tent" = 1 ]; then
            echo "up $cand: /bin/service up /service/$cand -label ${cand}_0 $cfg_opt -args instance=0 -period 5HZ"
            if bounded 12 /bin/service up "/service/$cand" -label "${cand}_0" \
                    -args instance=0 -period 5HZ $cfg_opt >"$svc_log" 2>&1; then
                cand_exit=0
            else
                cand_exit=$?
            fi
            echo "driver $cand: exit=$cand_exit"
        else
            if [ "$up_tent" = 2 ]; then
                echo "up $cand: 2.a tentativa com -c (RSS_COPY)"
            else
                echo "up $cand: tentativa $up_tent com -c (RSS_COPY)"
            fi
            if bounded 12 /bin/service -c up "/service/$cand" -label "${cand}_0" \
                    -args instance=0 -period 5HZ $cfg_opt >"$svc_log" 2>&1; then
                cand_exit=0
            else
                cand_exit=$?
            fi
            if [ "$up_tent" = 2 ]; then
                echo "driver $cand: exit=$cand_exit (com -c)"
            else
                echo "driver $cand: exit=$cand_exit (com -c, tentativa $up_tent)"
            fi
        fi
        if [ -s "$svc_log" ]; then
            echo "service($cand) disse:"
            head -n 3 "$svc_log"
        fi
        # GT-S61: `exit=0` NAO prova que o driver arrancou (sonda das 11:16):
        #   - saida do `service` com marca de parse/VFS -> a tentativa nao conta;
        #   - rasto do driver (rtl8169/bcm5762) sem a marca `anunciado` -> o
        #     driver nao chegou a correr -> repetir.
        if service_falou_no_log "$svc_log"; then
            echo "driver $cand: o service disse erro de config/VFS; tentativa nao conta"
            cand_exit=1
        fi
        case "$cand_exit" in
        0|16)
            if driver_tem_rasto "$cand"; then
                break
            fi
            echo "driver $cand: exit=$cand_exit mas o rasto nao tem 'anunciado' (nao arrancou); repetir"
            cand_exit=1
            ;;
        124|125)
            break
            ;;
        esac
        if [ "$up_tent" -ge 4 ]; then
            break
        fi
        sleep 1
        up_tent=$((up_tent + 1))
    done
    rm -f "$svc_log" 2>/dev/null
    case "$cand_exit" in
    0|16)
        # 2026-12-23 (S45): o 0/16 so' quer dizer que o servico ANUNCIOU.
        # Um driver de rede do MINIX anuncia-se sem tocar no hardware -- quem
        # decide e' o DL_CONF (inet_apontar + dl_conf_probe).  O
        # /var/run/girotron-net.driver so' e' escrito depois de VALIDADO.
        echo "driver=$cand anunciou-se (exit=$cand_exit)"
        net_console "driver $cand activo"
        return 0
        ;;
    124)
        # S47: o `service` (utilitario) nao recebeu o "pronto" do driver no
        # tecto, mas o RS JA' lancou o driver.  Nao se descarta o candidato
        # aqui: inet_apontar + dl_conf_probe decidem (e o derrubar_driver dos
        # candidatos seguintes limpa o que ficou).
        echo "driver=$cand sem resposta do RS em 12s; pode estar a inicializar -- o DL_CONF decide"
        net_console "driver $cand a inicializar (DL_CONF decide)"
        return 0
        ;;
    esac
    return 1
}

# 1. driver ---------------------------------------------------------------
# /proc/pci: o servico pci publica-o no procfs. O rc de ARRANQUE nao monta o
# procfs de proposito (mexer nos mounts no boot quebra as particoes do HD real).
#
# LENTIDAO (2026-12-20): aqui montava-se o procfs A PEDIDO (service -c up
# /service/procfs + mount -t procfs, duas tentativas, com um `sleep 1` e um
# laco de espera do inventario). No HP o mount falha (215/`fs_106_29f`) e
# `service up` + `mount` sao IPC no RS/VFS -- que no MINIX sao servidores
# unicos: enquanto decorrem, o rato (lido por /dev/mousemux) fica lento e a
# montagem das particoes do HD espera. O inventario PCI NAO e' necessario: sem
# /proc/pci os drivers sao tentados directamente (ver abaixo) e, se houver um
# inventario de uma execucao anterior, ele e' reaproveitado.
if [ ! -r /proc/pci ] && [ ! -s /var/run/girotron-net-pci.log ]; then
    # O pci NAO e' refrescado (`service refresh pci` derrubava o devmand/USB:
    # o devmand perdia /sys/events e parava os drivers do USB, deixando o
    # teclado e o rato instaveis -- causa medida em 2026-12-18).
    echo "ETAPA PCI: /proc/pci ausente e sem inventario anterior; pci NAO e' refrescado; sem montar procfs (lentidao); tentativa directa de drivers"
fi
if [ -r /proc/pci ]; then
    # Nunca mais de uma leitura e com tecto curto: cada `cat` e' I/O no VFS.
    bounded 5 cat /proc/pci >/var/run/girotron-net-pci.log 2>&1 || :
fi

# 2026-12-23 (S45): ESCOLHA DO DRIVER COM PROVA DE DL_CONF.
#
# O que estava mal: sem /proc/pci (o procfs nao e' montado nesta imagem) o
# netinit tentava os drivers pela lista cega, comecando pelo rtl8169.  Mas um
# driver de rede do MINIX ANUNCIA-SE antes de tocar no hardware -- o
# `service -c up` devolve 0 mesmo numa placa que nao existe (o driver fica em
# netdriver_receive a' espera do DL_CONF do inet).  O netinit aceitava esse 0
# como "driver activo":
#   - num QEMU com e1000 escolhia o rtl8169 (errado);
#   - o inet ficava preso no DL_CONF e o `ifconfig -I /dev/ip0` bloqueava no
#     ioctl;
#   - o estado acabava em `SEM-IP driver=rtl8169` ao fim de ~1 minuto; e,
#     nesse intervalo, o operador que repetia `rede`/`inet` via o lock a
#     ignorar os pedidos e o estado sempre em "A-LIGAR".
#
# Agora cada candidato so' fica escolhido se o DL_CONF FECHAR: com o inet
# apontado ao driver, o `ifconfig -I /dev/ip0` tem de TERMINAR em <= 4 s
# (dl_conf_probe); se ficar preso no ioctl, o driver nao corresponde a placa e
# derruba-se (inet + driver) para passar ao candidato seguinte.

# Aponta o inet a um driver: escreve o /etc/inet.conf, derruba o inet se
# estava de uma tentativa anterior e sobe-o de novo.  O inet le o
# /etc/inet.conf no arranque, logo a troca de driver exige derrubar + subir.
inet_apontar()
{
    inet_drv=$1
    printf 'eth0 %s 0 { default; };\n' "$inet_drv" >/etc/inet.conf
    echo "inet.conf: $(cat /etc/inet.conf 2>/dev/null)"
    if [ -f /var/run/girotron-inet.started ]; then
        bounded 2 /bin/service down inet >/dev/null 2>&1 || :
        rm -f /var/run/girotron-inet.started 2>/dev/null
    fi
    # TECTO CURTO (2026-12-20): 8 s (era 15) para o rato nao ficar preso no VFS.
    #
    # GT-S50 (sonda do HP, 2026-12-24 18:46): o `inet` NAO subia --
    #   /service/inet: Invalid argument
    #   /bin/service: couldn't get stat binary
    #   /etc/girotron-netinit: cannot create /tmp/girotron-bounded.<pid>: error 22
    # E' o `stat()` do proprio `service` a receber EINVAL do VFS
    # (`servers/vfs/utility.c: fetch_name()` converte qualquer falha do
    # `sys_datacopy_wrapper` em EINVAL) e no mesmo instante o subshell do
    # `bounded` tambem nao conseguia criar o ficheiro do status.  E' o
    # sistema, nao o driver.  Logo:
    #   1. SEM `-c` (RSS_COPY): o `inet` tem 464 KB e o RS le o ficheiro
    #      inteiro pelo VFS (servidor unico) para o copiar; o /etc/usr/rc do
    #      MINIX tambem nao usa `-c` (`up inet -script /etc/rs.inet -dev
    #      /dev/ip`);
    #   2. ate' 6 tentativas com 2 s: o EINVAL e' transitorio e a tentativa
    #      que falha no `stat` nao chega a lancar nada (repetir e' seguro);
    #      16 (EBUSY) = o inet ja' esta' a correr = sucesso.
    # GT-S60 (2026-12-27, sonda do HP das 09:17): as 3 tentativas gastavam-se
    # em ~2 s porque o `service` MORRE DEPRESSA e sem lancar nada (`no passwd
    # file entry for 'service'` = getpwnam a levar o EINVAL do VFS, exit=1) --
    # e no HP a janela do EINVAL dura mais do que isso (as 3 deram 125, 1, 1).
    # Passa a 6 tentativas com 2 s de espera (janela ~10 s, o dobro do que a
    # sonda mostrou) e um 16 de um inet subido por ESTA chamada (`inet_nosso`)
    # e' sucesso: nao se mata um inet que ja' leu o /etc/inet.conf novo.
    tentativa=1
    inet_rc=1
    inet_nosso=0
    # GT-S61: a saida do `service` do inet e' capturada para um ficheiro (para
    # se ver o que ele disse e para `service_falou_no_log`).
    inet_log=/tmp/girotron-inet-svc.$$
    while [ "$tentativa" -le 6 ]; do
        rm -f "$inet_log" 2>/dev/null
        bounded 8 /bin/service up /service/inet -dev /dev/ip >"$inet_log" 2>&1
        inet_rc=$?
        if [ -s "$inet_log" ]; then
            echo "service(inet) disse:"
            head -n 3 "$inet_log"
        fi
        # GT-S61: `service` sai com 0 mesmo quando morreu no parse_config /
        # no getpwnam (sonda das 11:16: `inet ativo` com o service a dizer
        # `parse error` / `Invalid argument`).  A saida com marca de falha
        # conta como tentativa falhada, qualquer que seja o exit.
        if service_falou_no_log "$inet_log"; then
            echo "INET-TENTATIVA $tentativa/6: o service disse erro de config/VFS"
            inet_rc=1
        fi
        case "$inet_rc" in
        0)
            inet_nosso=1
            break
            ;;
        16)
            if [ "$inet_nosso" = 1 ]; then
                echo "inet ja' a correr e foi subido por este netinit (16): ok"
                inet_rc=0
                break
            fi
            # GT-S56 (2026-12-25): 16 = EBUSY = JA' HA' UM INET A CORRER.  O
            # inet le o /etc/inet.conf SO' no arranque: se o que esta' vivo e'
            # o inet da tentativa ANTERIOR (outro driver), o DL_CONF do
            # candidato novo nunca sai -- era o que o HP mostrava (4
            # candidatos, todos `dl=0`, sem uma linha dos drivers).  Derruba-se
            # a forca (o handler do S51 nao sai com SIGTERM; o RS manda SIGKILL
            # ~2 s depois) e sobe-se outra vez com o inet.conf novo.
            echo "inet ja' estava a correr (16): a derrubar para aplicar $inet_drv"
            bounded 4 /bin/service down inet >/dev/null 2>&1 || :
            sleep 3
            rm -f "$inet_log" 2>/dev/null
            bounded 8 /bin/service up /service/inet -dev /dev/ip >"$inet_log" 2>&1
            inet_rc=$?
            echo "inet depois do down: exit=$inet_rc ($inet_drv)"
            if [ -s "$inet_log" ]; then
                echo "service(inet) disse:"
                head -n 3 "$inet_log"
            fi
            if service_falou_no_log "$inet_log"; then
                echo "INET-TENTATIVA $tentativa/6: o service disse erro de config/VFS"
                inet_rc=1
            fi
            if [ "$inet_rc" = 0 ]; then
                inet_nosso=1
                break
            fi
            ;;
        125)
            echo "INET-TENTATIVA $tentativa/6: o service correu mas o exit perdeu-se (VFS EINVAL?)"
            ;;
        esac
        echo "INET-TENTATIVA $tentativa/6 falhou (exit=$inet_rc) com $inet_drv"
        sleep 2
        tentativa=$((tentativa + 1))
    done
    cand_exit=$inet_rc
    rm -f "$inet_log" 2>/dev/null
    if [ "$inet_rc" != 0 ]; then
        echo "INET-FALHOU: o inet nao subiu com $inet_drv (6 tentativas, exit=$inet_rc)"
        return 1
    fi
    : >/var/run/girotron-inet.started
    echo "inet ativo com $inet_drv (tentativa $tentativa)"
    return 0
}

# A prova do driver (S46): o `ifconfig -I /dev/ip0` NAO prova o DL_CONF.
#
# O que estava mal (medido no HP, 2026-12-23, imagem e3dabbb2): o ifconfig usa
# O_NONBLOCK no NWIOGIPCONF (commands/ifconfig/ifconfig.c, get_ipconf) e
# responde "Host address not set" (EAGAIN) mesmo com o inet "em limbo" -- e o
# inet fica em limbo quando o DL_CONF responde ENXIO ou nunca responde
# (net/inet/generic/eth.c: NWIOGETHSTAT fica em NW_SUSPEND enquanto
# EPF_GOT_ADDR estiver a 0; net/inet/mnx_eth.c: DL_CONF_REPLY com erro fica
# "in limbo").  Com o ifconfig como prova, o rtl8169 (1.o da lista cega) era
# aceite mesmo sem placa: num QEMU com e1000 o netinit escolhia o rtl8169 e o
# estado acabava em `SEM-IP driver=rtl8169` -- o mesmo que o operador ve no HP.
#
# A prova e' o NWIOGETHSTAT sobre /dev/eth0 (e' o que o dhcpd faz em
# commands/dhcpd/devices.c, opendev(FT_ETHERNET)): o `hostaddr -e -E /dev/eth0`
# (commands/hostaddr/hostaddr.c) abre /dev/eth0 e faz ioctl(NWIOGETHSTAT) SEM
# alarm.  Com o DL_CONF fechado (EPF_GOT_ADDR) o inet responde e o hostaddr
# imprime o MAC do driver; sem ele o ioctl fica suspenso e o tecto mata-o.
# GT-S58 (2026-12-26): o driver JA' respondeu ENXIO (sem placa)?
#
# No HP (sonda de 26-12) o rtl8169 respondeu ENXIO em menos de 1 s
# (`DL_CONF recebido` -> `probe: pci_first_dev sem dispositivo` ->
# `DL_CONF -> ENXIO (re_seen=0)`) mas o `hostaddr -e -E /dev/eth0` ficou
# pendurado no NWIOGETHSTAT os 20 s do tecto -- o inet fica em limbo quando o
# DL_CONF_REPLY traz ENXIO (net/inet/generic/eth.c).  O mesmo para o e1000
# ("sem placa Intel no PCI -> DL_CONF ENXIO") e o virtio_net.
#
# `conta_sem_placa <candidato>` conta as marcas daquele candidato: as linhas
# dele no /var/log/messages (`rtl8169#0: sem placa`, `e1000#0: sem placa Intel
# no PCI -> DL_CONF ENXIO`) e o rasto proprio do rtl8169 (que e' TRUNCADO no
# arranque de cada instancia, GT-S58 no driver).  A contagem e' tirada em
# `tentar_candidato` ANTES do `service up` do driver: o DL_CONF pode chegar
# (e o ENXIO ser escrito) ainda durante o `inet_apontar`, antes de o
# dl_conf_probe arrancar -- foi o que o ensaio qwin-s58 mostrou.
conta_sem_placa()
{
    sp_cand=$1
    sp_n=0
    if [ -r /var/log/messages ]; then
        sp_m=$(/usr/bin/tail -n 80 /var/log/messages 2>/dev/null |
            grep -c -e "$sp_cand.*ENXIO" -e "$sp_cand.*sem placa" \
                -e "$sp_cand.*No device found" 2>/dev/null)
        case "$sp_m" in ''|*[!0-9]*) sp_m=0 ;; esac
        sp_n=$sp_m
    fi
    if [ "$sp_cand" = rtl8169 ] && [ -r /var/run/girotron-rtl8169.log ]; then
        sp_m=$(grep -c 'DL_CONF -> ENXIO' /var/run/girotron-rtl8169.log \
            2>/dev/null)
        case "$sp_m" in ''|*[!0-9]*) sp_m=0 ;; esac
        sp_n=$((sp_n + sp_m))
    fi
    # GT-S59: o bcm5762 (Broadcom BCM5762 do HP) escreve o seu proprio rasto,
    # truncado em cada arranque -- mesma prova de "sem placa" que o rtl8169.
    if [ "$sp_cand" = bcm5762 ] && [ -r /var/run/girotron-bcm5762.log ]; then
        sp_m=$(grep -c 'DL_CONF -> ENXIO' /var/run/girotron-bcm5762.log \
            2>/dev/null)
        case "$sp_m" in ''|*[!0-9]*) sp_m=0 ;; esac
        sp_n=$((sp_n + sp_m))
    fi
    echo "$sp_n"
}
dl_conf_probe()
{
    probe_cand=$1
    rm -f /tmp/girotron-drvprobe.log 2>/dev/null
    # `sp_antes` vem de tentar_candidato (contado ANTES do `service up` do
    # driver): a linha ENXIO pode ser escrita ainda durante o inet_apontar.
    case "$sp_antes" in ''|*[!0-9]*) sp_antes=0 ;; esac
    /usr/bin/hostaddr -e -E /dev/eth0 >/tmp/girotron-drvprobe.log 2>&1 &
    probe_pid=$!
    probe_i=0
    # TECTO 20 s (S56; era 15 no S47, 10 no S46, 4 no S45): o DL_CONF so' fecha
    # depois de o driver inicializar o hardware (o e1000/reset+EEPROM e o
    # rtl8169/mdio com micro_delay levam segundos no QEMU TCG e no HP) e, desde
    # o S47, um `service up` que estoure o tecto (124) tambem chega aqui -- o
    # driver pode ainda estar a inicializar quando o hostaddr e' lancado.
    while [ "$probe_i" -lt 20 ]; do
        if ! kill -0 "$probe_pid" 2>/dev/null; then
            break
        fi
        sleep 1
        probe_i=$((probe_i + 1))
        # GT-S58: o driver ja' disse ENXIO (sem placa) -- nao se esperam os
        # 20 s do tecto nem se deixa o hostaddr pendurado no ioctl.
        if [ "$(conta_sem_placa "$probe_cand")" -gt "$sp_antes" ]; then
            kill -KILL "$probe_pid" 2>/dev/null
            echo "DL_CONF: o driver $probe_cand respondeu ENXIO (sem placa) em ${probe_i}s"
            net_console "DL_CONF nao fechou (driver sem placa)"
            return 1
        fi
    done
    if kill -0 "$probe_pid" 2>/dev/null; then
        kill -KILL "$probe_pid" 2>/dev/null
        echo "DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)"
        net_console "DL_CONF nao fechou (driver sem placa)"
        return 1
    fi
    probe_line=$(head -n 1 /tmp/girotron-drvprobe.log 2>/dev/null)
    case "$probe_line" in
    ''|*Unable*|*refused*|*failed*)
        echo "DL_CONF: hostaddr respondeu com erro ($probe_line)"
        net_console "DL_CONF nao fechou ($probe_line)"
        return 1
        ;;
    esac
    echo "DL_CONF: hostaddr respondeu ($probe_line)"
    return 0
}

# Derruba o que ficou de uma tentativa falhada (o inet primeiro: o driver nao
# pode sair com o inet pendurado no DL_CONF).  S46: o `service down` usa o
# LABEL com que o driver subiu (`<driver>_0`, ver try_driver).
derrubar_driver()
{
    net_driver=
    rm -f /var/run/girotron-net.driver 2>/dev/null
    rm -f /var/run/girotron-inet.started 2>/dev/null
    bounded 2 /bin/service down inet >/dev/null 2>&1 || :
    # S48: o exit do `down` do driver fica no log (124 = o RS nao respondeu no
    # tecto) e, logo a seguir, as linhas que o driver escreveu no
    # /var/log/messages -- e' aqui que aparece o que o HP nunca mostrou:
    # "rtl8169: ... bar0=... registos em MMIO/I/O ...", "sem placa ->
    # DL_CONF ENXIO", "reset failed", ou o "Warning: system service N couldn't
    # exit" do exit() negado (SYS_EXIT, pedido 53).
    # GT-S58: 4 s (era 2).  No ensaio qwin-s58 (26-12) o down do rtl8169 deu
    # 124 depois de o `inet` ter sido derrubado no mesmo instante (o RS e' um
    # servico unico e estava ocupado com o down do inet + o driver): com 2 s o
    # `service` desistia e o driver so' morria mais tarde pelo SIGKILL do RS.
    bounded 4 /bin/service down "${1}_0" >/dev/null 2>&1
    down_exit=$?
    echo "derrubar $1: service down ${1}_0 exit=$down_exit"
    m=$(mensagens_rede 5)
    if [ -n "$m" ]; then
        echo "mensagens depois de derrubar $1:"
        echo "$m"
    fi
    # GT-S61: o rasto do candidato que acabou de ser derrubado.  O
    # `preparar_rasto <cand>` do candidato seguinte trunca-o, por isso e' aqui
    # (e nao so' no fim) que se ve' se o driver chegou a correr e onde parou.
    if [ -r "/var/run/girotron-${1}.log" ] && [ -s "/var/run/girotron-${1}.log" ]; then
        echo "rasto de $1 (/var/run/girotron-${1}.log):"
        /usr/bin/tail -n 10 "/var/run/girotron-${1}.log"
    fi
}

# GT-S51: o `devmand` NAO e' um servico do `service` -- e' o rc.local que o
# lanca (`/bin/sh /etc/girotron-devmand-run &`); o supervisor faz wait(),
# escreve /var/run/girotron-devmand.status ("EXECUTANDO pid=N" /
# "TERMINOU pid=N exit=N") e SAI.  Se o devmand morrer (no HP morreu as
# 18:45:35 com `could not open event file /sys/events` -- o mesmo EINVAL do
# VFS que impede o `inet` de subir, GT-S50), ninguem o repoe e o teclado/rato
# USB ficam sem gestor.  Aqui repoe-se UMA vez, e so' se o /sys/events for
# legivel (sem ele o devmand morre no mesmo open e so' se perdia tempo).
repor_devmand()
{
    dv_pid=
    if [ -r /var/run/devmand.pid ]; then
        dv_pid=$(cat /var/run/devmand.pid 2>/dev/null)
    fi
    case "$dv_pid" in ''|*[!0-9]*) dv_pid= ;; esac
    if [ -n "$dv_pid" ] && kill -0 "$dv_pid" 2>/dev/null; then
        echo "devmand vivo (pid=$dv_pid); nada a repor"
        return 0
    fi
    if [ ! -r /etc/girotron-devmand-run ] || [ ! -x /usr/bin/devmand ]; then
        echo "devmand ausente (/etc/girotron-devmand-run ou /usr/bin/devmand); nada a repor"
        return 0
    fi
    if [ ! -r /sys/events ]; then
        echo "devmand morto (pid=${dv_pid:-ausente}) mas /sys/events ilegivel (EINVAL do VFS?); reposicao adiada"
        return 1
    fi
    echo "devmand morto (pid=${dv_pid:-ausente}); a repor (1 tentativa)"
    /bin/sh /etc/girotron-devmand-run >/dev/null 2>&1 &
    dv_i=0
    while [ "$dv_i" -lt 4 ]; do
        sleep 1
        dv_i=$((dv_i + 1))
        dv_pid=
        if [ -r /var/run/devmand.pid ]; then
            dv_pid=$(cat /var/run/devmand.pid 2>/dev/null)
        fi
        case "$dv_pid" in ''|*[!0-9]*) dv_pid= ;; esac
        if [ -n "$dv_pid" ] && kill -0 "$dv_pid" 2>/dev/null; then
            echo "devmand reposto (pid=$dv_pid)"
            net_console "devmand reposto (pid=$dv_pid)"
            return 0
        fi
    done
    echo "devmand NAO reposto ($dv_i s sem pid vivo; ver /var/run/girotron-devmand.status)"
    return 1
}

# GT-S50: os tres passos de um candidato, dizendo QUAL falhou.
#   passo_falhou = up | inet | dl   (vazio quando o candidato passa)
#   cand_exit    = o exit do passo que falhou
# Antes o log dizia sempre "(DL_CONF nao fechou)", mesmo quando o que
# falhou foi o `inet` (sonda do HP, S50).
# GT-S59 (2026-12-26): os drivers correm como SERVICE_LOGIN (uid 12 -- ver
# commands/service/parse.c, do_config) e o /var/run e o /tmp sao do root
# (0755): o `open("/var/run/girotron-bcm5762.log", O_CREAT)` do driver da'
# EACCES.  O ensaio qwin-s59f (QEMU) apanhou-o:
#
#     bcm5762: rasto: open /var/run/girotron-bcm5762.log falhou
#              (errno=13 uid=12); alternativa /tmp/... fd=-1
#
# O rtl8169 do S56 so' escrevia o /var/run/girotron-rtl8169.log quando o
# ficheiro JA' existia (na imagem/arranque anterior).  Aqui, ainda como root
# e antes do `service up`, cria-se o ficheiro (se faltar) e da'-se 0666 ao
# driver para poder acrescentar linhas.  O driver faz unlink() no init, mas
# como uid 12 nao pode apagar dentro do /var/run do root, o ficheiro fica.
preparar_rasto()
{
    for _pr in /var/run/girotron-rtl8169.log \
            /var/run/girotron-bcm5762.log /tmp/girotron-bcm5762.log; do
        [ -e "$_pr" ] || : >"$_pr" 2>/dev/null || continue
        /bin/chmod 666 "$_pr" 2>/dev/null || :
    done
    # GT-S61: o rasto do candidato que vai ser testado AGORA comeca limpo --
    # so' assim a marca `anunciado` prova que o driver arrancou nesta
    # tentativa (`driver_tem_rasto`).  O rasto dos outros candidatos fica como
    # estava; o deste e' copiado para o log no `derrubar_driver`.
    if [ -n "$1" ]; then
        : >"/var/run/girotron-$1.log" 2>/dev/null || :
        /bin/chmod 666 "/var/run/girotron-$1.log" 2>/dev/null || :
    fi
}

tentar_candidato()
{
    passo_falhou=up
    preparar_rasto "$1"
    # GT-S58: contagem das marcas de "sem placa" ANTES do `service up` (o
    # DL_CONF pode chegar durante o inet_apontar -- ver conta_sem_placa).
    sp_antes=$(conta_sem_placa "$1")
    try_driver "$1" || return 1
    passo_falhou=inet
    inet_apontar "$1" || return 1
    passo_falhou=dl
    cand_exit=0
    dl_conf_probe "$1" || return 1
    passo_falhou=
    return 0
}

# GT-S50: se o passo que falhou foi o `inet`, repete-se o MESMO
# candidato uma vez (o driver nao teve culpa).  Deixa `passo_falhou` e
# `cand_exit` do ultimo passo.
candidato_com_repeticao()
{
    tent=1
    while :; do
        if tentar_candidato "$1"; then
            return 0
        fi
        if [ "$passo_falhou" != inet ] || [ "$tent" -ge 2 ]; then
            return 1
        fi
        echo "candidato $1: o inet falhou (tentativa $tent/2); repetir"
        tent=$((tent + 1))
        derrubar_driver "$1"
    done
}

drv=
if [ -r /var/run/girotron-net.driver ]; then
    drv=$(cat /var/run/girotron-net.driver 2>/dev/null)
    case "$drv" in
    e1000|virtio_net|rtl8169|rtl8139|bcm5762) ;;
    *) drv= ;;
    esac
fi
# Inventario PCI (quando existe): casa pelo ID do dispositivo (vendor:device)
# onde ele estiver na linha.  O procfs imprime o ID em MAIUSCULAS e o
# /etc/girotron-net-pci em minusculas -- por isso `grep -qi` (com `grep -q` o
# 10ec:8168 nunca casava com o 10EC:8168 e o resultado era SEM-DRIVER em todas
# as maquinas, com a placa presente; 2026-12-09).
# 2026-12-23 (S45): o inventario volta a ler-se para `drv` (na reescrita
# passou a `inv`). O _tools/tests/test_girotron_net_pci.py extrai EXATAMENTE
# este `while` (termina em `done </etc/girotron-net-pci`) e espera o
# resultado em `drv`. Sem inventario (procfs nao montado) o `grep` nao casa
# nada e o `drv` lembrado em /var/run/girotron-net.driver (lido acima) mantem-se.
inv_drv=$drv
drv=
while read -r pci_id pci_driver; do
    [ -n "$pci_id" ] || continue
    [ -n "$pci_driver" ] || continue
    if grep -qi "$pci_id" /var/run/girotron-net-pci.log 2>/dev/null; then
        drv=$pci_driver
        break
    fi
done </etc/girotron-net-pci
if [ -z "$drv" ] && [ -n "$inv_drv" ]; then
    drv=$inv_drv
fi
if [ -n "$drv" ] && [ ! -x "/service/$drv" ]; then
    echo "aviso: /service/$drv nao existe; a ignorar o candidato conhecido"
    drv=
fi

net_driver=
# S48: uma linha so' com o veredicto de cada candidato.  A sonda mostra apenas
# os ultimos 1536 bytes do girotron-net.log; o resumo fica no FIM do log.
resumo=
# GT-S51: poe o devmand de pe antes de mexer nos drivers (o mesmo EINVAL do VFS
# que derruba o inet tambem o derrubou no HP).
repor_devmand
# GT-S56: e o driver `log` + syslogd, que no HP nao arrancavam (o rc.local
# prendia o /usr/etc/rc no worker do boot-log USB) -- sem /var/log/messages os
# printf() dos drivers nao sao visiveis em lado nenhum.
repor_log

# 1a. o candidato conhecido (lembrado da ultima vez ou do inventario PCI).
if [ -n "$drv" ]; then
    net_progress "driver $drv"
    echo "a testar /service/$drv"
    if candidato_com_repeticao "$drv"; then
        net_driver=$drv
        resumo="$resumo $drv=OK"
    else
        resumo="$resumo $drv=nao($passo_falhou=$cand_exit)"
        echo "DRIVER-FALHOU driver=$drv ($passo_falhou falhou, exit=$cand_exit)"
        net_progress "driver $drv falhou"
        derrubar_driver "$drv"
    fi
fi
# 1b. lista cega: sem inventario PCI (procfs indisponivel), ou depois de o
# candidato conhecido falhar.  A ordem mantem-se (o Realtek do HP em primeiro).
if [ -z "$net_driver" ]; then
    i=0
    for cand in rtl8169 bcm5762 e1000 rtl8139 virtio_net; do
        i=$((i + 1))
        [ "$cand" = "$drv" ] && continue
        [ -x "/service/$cand" ] || continue
        net_progress "driver $cand ($i/5)"
        echo "a testar /service/$cand"
        if candidato_com_repeticao "$cand"; then
            net_driver=$cand
            resumo="$resumo $cand=OK"
            break
        fi
        resumo="$resumo $cand=nao($passo_falhou=$cand_exit)"
        echo "DRIVER-FALHOU driver=$cand ($passo_falhou falhou, exit=$cand_exit)"
        derrubar_driver "$cand"
    done
fi
if [ -z "$net_driver" ]; then
    # Nao basta dizer "sem driver": o inventario bruto do /proc/pci fica
    # guardado e uma copia curta vai para o ficheiro que a sonda mostra.
    echo "SEM-DRIVER: nenhum driver ethernet passou o DL_CONF"
    head -10 /var/run/girotron-net-pci.log >/var/run/girotron-net-devices.log \
        2>/dev/null || :
    if [ -s /var/run/girotron-net-devices.log ]; then
        echo "SEM-DRIVER: o /proc/pci diz isto (inventario completo em /var/run/girotron-net-pci.log):"
        cat /var/run/girotron-net-devices.log
    else
        echo "SEM-DRIVER: sem inventario PCI (procfs nao montado); a lista cega nao validou nenhum driver"
    fi
    echo "SEM-DRIVER (ver /var/run/girotron-net-pci.log)" >"$net_status"
    # S48: veredicto por candidato + o que os drivers disseram (as linhas
    # ficam no FIM do log: sao as que a sonda mostra).
    echo "RESUMO:$resumo"
    echo "mensagens dos drivers (via /var/log/messages):"
    mensagens_rede 8
    rasto_driver
    diagnostico_vfs
    net_console "SEM-DRIVER: nenhum driver validou o DL_CONF"
    exit 1
fi
echo "$net_driver" >/var/run/girotron-net.driver
echo "driver=$net_driver VALIDADO (DL_CONF ok)"
echo "RESUMO:$resumo"
rasto_driver
net_console "driver $net_driver activo"

# 4. endereco -------------------------------------------------------------
if [ "$net_mode" = "estatico" ] && [ -n "$net_cfg_ip" ]; then
    if [ -r /var/run/girotron-dhcp.pid ]; then
        dhcp_pid=$(cat /var/run/girotron-dhcp.pid)
        case "$dhcp_pid" in
        ''|*[!0-9]*) ;;
        *) kill "$dhcp_pid" 2>/dev/null || true ;;
        esac
        rm -f /var/run/girotron-dhcp.pid
    fi
    # IP estatico escolhido no modal CONFIGURAR INTERNET (CTRL+ALT+N).
    echo "modo estatico: ip=$net_cfg_ip mascara=${net_cfg_mask:-255.255.255.0} gw=${net_cfg_gw:-sem}"
    if bounded 8 ifconfig -I /dev/ip0 -h "$net_cfg_ip" -n "${net_cfg_mask:-255.255.255.0}"; then
        net_ip=$net_cfg_ip
        echo "ifconfig: address $net_ip"
        if [ -n "$net_cfg_gw" ]; then
            if bounded 8 add_route -g "$net_cfg_gw"; then
                echo "gateway por omissao: $net_cfg_gw"
            else
                echo "aviso: add_route ($net_cfg_gw) falhou"
                echo "SEM-ROTA driver=$net_driver ip=$net_ip gw=$net_cfg_gw" >"$net_status"
                exit 1
            fi
        fi
    else
        echo "aviso: ifconfig (ip estatico $net_cfg_ip) falhou"
    fi
else
    # DHCP: o ifconfig do MINIX escreve "address <ip>" (nao "inet <ip>").
    # Espera ate ~15 s pelo endereco (o DHCP pode demorar).
    dhcp_pid=
    if [ -r /var/run/girotron-dhcp.pid ]; then
        dhcp_pid=$(cat /var/run/girotron-dhcp.pid)
    fi
    case "$dhcp_pid" in ''|*[!0-9]*) dhcp_pid= ;; esac
    if [ -z "$dhcp_pid" ] || ! kill -0 "$dhcp_pid" 2>/dev/null; then
        # S46: `-d1` -- o dhcpd herda o stdout do netinit (exec >> log) e
        # passa a registar o que faz: "Sent DHCP packet", "Nothing more to
        # do! Starting over..." (este ultimo = o opendev(FT_ETHERNET) /
        # NWIOGETHSTAT nao respondeu em 1 s: sem DL_CONF o ioctl fica
        # suspenso e o alarm(1) do dhcpd interrompe-o).  Sem `-d` um DHCP
        # falhado era invisivel no /var/run/girotron-net.log.
        dhcpd -d1 &
        dhcp_pid=$!
        echo "$dhcp_pid" >/var/run/girotron-dhcp.pid
        echo "dhcpd lancado (pid $dhcp_pid, -d1)"
    fi
    net_ip=
    net_progress "dhcp"
    tries=0
    # 2026-12-21 (S43): 8 tentativas com tecto de 2 s (era 15 x 3 s). Quando o
    # driver nao corresponde a' placa o `ifconfig -I /dev/ip0` fica preso no
    # ioctl (o inet espera pelo DL_CONF de um driver que morreu): 15 x 3 s
    # seguravam o VFS quase um minuto e o estado ficava em "A-LIGAR" -- era a
    # queixa do operador ("o drive fica em estado de ativacao"). Agora o laco
    # termina em ~16 s e publica SEM-IP, que e' o que a sonda/modal mostram.
    while [ "$tries" -lt 8 ]; do
        # 2026-12-21 (S43): o `ifconfig` corre em SEGUNDO PLANO e o script
        # espera 2 s. Quando o driver nao corresponde a' placa, o ioctl em
        # /dev/ip0 fica preso (o inet espera pelo DL_CONF de um driver que
        # morreu): um `ifconfig` sincrono -- mesmo com `bounded` -- prendia o
        # netinit no estado "A-LIGAR" para sempre. Aqui o script segue sempre.
        ifconfig -I /dev/ip0 >/var/run/girotron-ifconfig.log 2>&1 &
        ifconfig_pid=$!
        sleep 2
        kill -KILL "$ifconfig_pid" 2>/dev/null || true
        net_ip=$(sed -n 's/.*address \([0-9][0-9.]*\).*/\1/p' \
            /var/run/girotron-ifconfig.log 2>/dev/null | head -n 1)
        case "$net_ip" in
        ''|0.0.0.0|127.*|255.255.255.255) net_ip= ;;
        *) break ;;
        esac
        tries=$((tries + 1))
    done
fi
ifconfig -a >/var/run/girotron-ifconfig.log 2>&1 &
ifconfig_all_pid=$!
sleep 2
kill -KILL "$ifconfig_all_pid" 2>/dev/null || true
if [ -z "$net_ip" ]; then
    echo "SEM-IP driver=$net_driver modo=$net_mode" >"$net_status"
    echo "sem endereco utilizavel; nao anunciar rede ativa"
    echo "RESUMO:$resumo"
    echo "mensagens dos drivers (via /var/log/messages):"
    mensagens_rede 8
    net_console "SEM-IP driver=$net_driver modo=$net_mode (sem endereco)"
    # S46: o dhcpd NAO fica em loop para sempre quando nao ha endereco.  Sem
    # DL_CONF cada tentativa do dhcpd (open(/dev/eth0) + NWIOGETHSTAT suspenso
    # + EINTR do alarm(1), a cada ~3 s) deixa um pedido pendurado no inet;
    # em vez de um laco infinito a competir com o VFS/RS (o teclado e o rato
    # ficam lentos), mata-se aqui -- o proximo `rede`/`inet` volta a lancar
    # um.  Com o DL_CONF fechado o dhcpd fica (renova o lease).
    if [ -r /var/run/girotron-dhcp.pid ]; then
        dhcp_pid=$(cat /var/run/girotron-dhcp.pid 2>/dev/null)
        case "$dhcp_pid" in
        ''|*[!0-9]*) ;;
        *) kill -KILL "$dhcp_pid" 2>/dev/null || true ;;
        esac
        rm -f /var/run/girotron-dhcp.pid 2>/dev/null
    fi
    # 2026-12-21 (S43): o inet ficou preso no ioctl (o driver nao corresponde
    # a' placa) e o marcador `girotron-inet.started` impedia um pedido
    # seguinte de voltar a subir o inet -- o operador repetia `inet` e nada
    # mudava. Limpa-se o marcador e derrubam-se os servicos, para o proximo
    # pedido comecar do zero.
    rm -f /var/run/girotron-inet.started 2>/dev/null
    bounded 2 /bin/service down inet >/dev/null 2>&1 || :
    bounded 2 /bin/service down "${net_driver}_0" >/dev/null 2>&1 || :
    exit 1
fi
echo "CONFIGURADO driver=$net_driver ip=$net_ip internet=nao-verificada" >"$net_status"
net_console "ip=$net_ip driver=$net_driver; a verificar a internet"

# 4b. Prova de conectividade -------------------------------------------------
# Um endereco local nao prova acesso a Internet. Faz-se um ping curto ao
# router (gateway) e, se ele responder, ao 8.8.8.8. E isto que distingue
# "tem endereco" de "conecta" -- era a queixa "nao consegue conectar".
ping_ok=nao
gw=
if [ -r /var/run/girotron-ifconfig.log ]; then
    gw=$(sed -n 's/.*gateway \([0-9][0-9.]*\).*/\1/p' \
        /var/run/girotron-ifconfig.log 2>/dev/null | head -n 1)
fi
if [ -z "$gw" ]; then
    # O dhcpd do MINIX deixa a rota por omissao na tabela: o `netstat -rn`
    # mostra-a. Sem gateway conhecido tenta-se so o endereco publico.
    gw=$(bounded 4 netstat -rn 2>/dev/null |
        sed -n 's/^default[ 	]*\([0-9][0-9.]*\).*/\1/p' | head -n 1)
fi
# S57: `-w 3` -- sem isto o `ping -c 1` do MINIX espera MAX(2*tmax,10*interval)
# = 10 s pela resposta e o `bounded 6` matava-o antes de ele concluir (o ping
# do MINIX tem a opcao -w maxwait, ver sbin/ping/ping.c: `last = now + maxwait`).
if [ -n "$gw" ]; then
    if bounded 6 /sbin/ping -c 1 -w 3 "$gw" \
            >/var/run/girotron-ping.log 2>&1; then
        ping_ok=gw
    fi
fi
# GT-S57 (2026-12-25): no MINIX desta imagem NAO existe `netstat`
# (/sbin/netstat e /usr/bin/netstat: FALTA na RAM-root, verificado com
# Patch-GiroTron-RamRootFile.py --info).  Em modo DHCP o `gw` ficava por isso
# SEMPRE vazio, o ping ao router nunca era feito e -- porque o ping ao
# endereco publico exigia `ping_ok != nao` -- o `internet=` ficava em "nao"
# mesmo com a rede a funcionar: no ensaio S57 (QEMU/e1000) o log dizia
#   rede: CONFIGURADO ip=10.0.2.15 internet=nao
#   conectividade: nao (gw=desconhecido)
# e o icone NET nunca passava a verde.  O dhcpd do MINIX anuncia o router ao
# proprio inet (IRDP: dhcpd.c icmp_advert / "Sent advert for ... to self"), o
# que instala a rota por omissao; sem gateway conhecido tenta-se entao
# directamente o endereco publico, com duas tentativas (a rota pode ser posta
# um instante depois do ACK do DHCP).
if [ "$ping_ok" != "nao" ] || [ -z "$gw" ]; then
    s57pings=0
    for s57alvo in 8.8.8.8 8.8.8.8 1.1.1.1; do
        if bounded 6 /sbin/ping -c 1 -w 3 "$s57alvo" \
                >/var/run/girotron-ping.log 2>&1; then
            ping_ok=internet
            break
        fi
        s57pings=$((s57pings + 1))
        [ "$s57pings" -lt 3 ] && sleep 1
    done
fi
if [ "$ping_ok" = "nao" ] && [ -s /var/run/girotron-ping.log ]; then
    echo "ping (ultima tentativa):"
    tail -n 4 /var/run/girotron-ping.log 2>/dev/null
fi
echo "conectividade: $ping_ok (gw=${gw:-desconhecido})"
echo "CONFIGURADO driver=$net_driver ip=$net_ip internet=$ping_ok" >"$net_status"
net_console "CONFIGURADO ip=$net_ip internet=$ping_ok"

# 4c. Prova tardia (GT-S57) -------------------------------------------------
# No ensaio S57 o `ping 8.8.8.8` feito AQUI (logo depois do ACK do DHCP) deu
# "1 packets transmitted, 0 packets received" e, 90 s mais tarde, na mesma
# sessao, o mesmo ping respondeu (`64 bytes from 8.8.8.8 ... ttl=255`).  O
# endereco e' atribuido antes de a rota por omissao existir (o dhcpd do MINIX
# anuncia o router ao proprio inet por IRDP, dhcpd.c icmp_advert) e o icone
# NET ficava amarelo mesmo com a Internet a funcionar.  Em vez de segurar o
# netinit (e o lock) mais um minuto, fica uma prova em segundo plano que sobe
# o estado a verde quando o endereco publico responder -- mas so' se o estado
# ainda for o "CONFIGURADO ... internet=nao" que este script acabou de
# escrever (um netinit novo, ou um SEM-IP, nao e' sobrescrito).
if [ "$ping_ok" = "nao" ]; then
    (
        sleep 5
        s57n=0
        while [ "$s57n" -lt 30 ]; do
            atual=$(cat "$net_status" 2>/dev/null)
            case "$atual" in
            CONFIGURADO*internet=nao*) ;;
            *) break ;;
            esac
            if /sbin/ping -c 1 -w 2 8.8.8.8 >/var/run/girotron-ping.log 2>&1
            then
                echo "conectividade tardia: 8.8.8.8 respondeu ao fim de" \
                    "$((s57n * 5 + 5)) s"
                echo "CONFIGURADO driver=$net_driver ip=$net_ip internet=internet" \
                    >"$net_status"
                net_console "CONFIGURADO ip=$net_ip internet=internet (tardia)"
                break
            fi
            s57n=$((s57n + 1))
            sleep 5
        done
    ) &
fi

# 5. ai_netd (Master/Slave em TCP puro, 8080) -----------------------------
# Um endereco local nao prova acesso a Internet nem disponibilidade de sockets.
if [ -z "$net_ip" ]; then
    echo "ai_netd: sem IP (modo=$net_mode); nao arranca -- configure a rede"
elif [ -x /service/ai_netd ] && [ ! -f /var/run/girotron-ai-netd.pid ]; then
    role=$(/bin/sysenv girotron_ai_role 2>/dev/null) || role=
    [ -n "$role" ] || role=off
    port=$(/bin/sysenv girotron_ai_port 2>/dev/null) || port=
    [ -n "$port" ] || port=8080
    case "$role" in
    master|slave|off) ;;
    *)
        echo "ai_netd: papel invalido '$role'; nao arranca"
        role=off
        ;;
    esac
    if [ "$role" != off ]; then
        /service/ai_netd --role "$role" --port "$port" \
            --nodes 2 --rounds 200 >>/var/run/girotron-ai-netd.log 2>&1 &
        echo "$!" >/var/run/girotron-ai-netd.pid
        echo "ai_netd lancado (papel=$role porta=$port pid=$!)"
    fi
fi
echo "estado: $(cat "$net_status" 2>/dev/null)"
exit 0