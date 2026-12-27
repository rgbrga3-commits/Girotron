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
bounded()
{
    limit=$1
    shift
    bounded_status=/tmp/girotron-bounded.$$
    rm -f "$bounded_status" 2>/dev/null
    ( "$@"; echo "$?" >"$bounded_status" ) &
    command_pid=$!
    elapsed=0
    while [ "$elapsed" -lt "$limit" ]; do
        if [ -s "$bounded_status" ]; then
            break
        fi
        sleep 1
        elapsed=$((elapsed + 1))
    done
    result=
    if [ -s "$bounded_status" ]; then
        result=$(cat "$bounded_status" 2>/dev/null)
    fi
    rm -f "$bounded_status" 2>/dev/null
    case "$result" in
    ''|*[!0-9]*)
        # Tecto esgotado: o filho ainda nao escreveu o status. Mata-se e
        # SEGUE-SE -- e' o que impede o estado "A-LIGAR" eterno quando o
        # `service -c up` fica bloqueado no IPC do RS.
        kill -TERM "$command_pid" 2>/dev/null || true
        kill -KILL "$command_pid" 2>/dev/null || true
        result=124
        echo "comando: $* tempo esgotado (${limit}s); a seguir"
        ;;
    *)
        echo "comando: $* exit=$result"
        ;;
    esac
    return "$result"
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
    [ -x "/service/$cand" ] || return 1
    # SEM `-label`: o RS so' aceita labels que existam em /etc/system.conf
    # (ou em /etc/system.conf.d/<label>). O label por omissao e' o nome do
    # binario (rtl8169), que existe em /etc/system.conf.d/rtl8169.
    # TECTO CURTO: 4 s por driver -- um driver que nao encontra a placa morre
    # logo; o tecto so' existe para o caso de ficar preso.
    if bounded 4 /bin/service -c up "/service/$cand" -args instance=0 \
            >/dev/null 2>&1; then
        cand_exit=0
    else
        cand_exit=$?
    fi
    echo "driver $cand: exit=$cand_exit"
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
    if ! bounded 8 /bin/service -c up /service/inet -dev /dev/ip; then
        echo "INET-FALHOU: o inet nao subiu com $inet_drv"
        return 1
    fi
    : >/var/run/girotron-inet.started
    echo "inet ativo com $inet_drv"
    return 0
}

# A prova do driver: com o inet apontado a ele, o ifconfig -I /dev/ip0 TEM de
# terminar.  Se ficar preso no ioctl (o inet a' espera do DL_CONF de um driver
# que nao tem placa), o driver nao serve.
dl_conf_probe()
{
    rm -f /tmp/girotron-drvprobe.log 2>/dev/null
    /usr/bin/ifconfig -I /dev/ip0 >/tmp/girotron-drvprobe.log 2>&1 &
    probe_pid=$!
    probe_i=0
    while [ "$probe_i" -lt 4 ]; do
        if ! kill -0 "$probe_pid" 2>/dev/null; then
            break
        fi
        sleep 1
        probe_i=$((probe_i + 1))
    done
    if kill -0 "$probe_pid" 2>/dev/null; then
        kill -KILL "$probe_pid" 2>/dev/null
        echo "DL_CONF: ifconfig ficou preso no ioctl (driver sem placa?)"
        return 1
    fi
    echo "DL_CONF: ifconfig respondeu ($(head -n 1 /tmp/girotron-drvprobe.log 2>/dev/null))"
    return 0
}

# Derruba o que ficou de uma tentativa falhada (o inet primeiro: o driver nao
# pode sair com o inet pendurado no DL_CONF).
derrubar_driver()
{
    net_driver=
    rm -f /var/run/girotron-net.driver 2>/dev/null
    rm -f /var/run/girotron-inet.started 2>/dev/null
    bounded 2 /bin/service down inet >/dev/null 2>&1 || :
    bounded 2 /bin/service down "$1" >/dev/null 2>&1 || :
}

drv=
if [ -r /var/run/girotron-net.driver ]; then
    drv=$(cat /var/run/girotron-net.driver 2>/dev/null)
    case "$drv" in
    e1000|virtio_net|rtl8169|rtl8139) ;;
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
# 1a. o candidato conhecido (lembrado da ultima vez ou do inventario PCI).
if [ -n "$drv" ]; then
    net_progress "driver $drv"
    echo "a testar /service/$drv"
    if try_driver "$drv" && inet_apontar "$drv" && dl_conf_probe; then
        net_driver=$drv
    else
        echo "DRIVER-FALHOU driver=$drv (DL_CONF nao fechou)"
        net_progress "driver $drv falhou"
        derrubar_driver "$drv"
    fi
fi
# 1b. lista cega: sem inventario PCI (procfs indisponivel), ou depois de o
# candidato conhecido falhar.  A ordem mantem-se (o Realtek do HP em primeiro).
if [ -z "$net_driver" ]; then
    i=0
    for cand in rtl8169 e1000 rtl8139 virtio_net; do
        i=$((i + 1))
        [ "$cand" = "$drv" ] && continue
        [ -x "/service/$cand" ] || continue
        net_progress "driver $cand ($i/4)"
        echo "a testar /service/$cand"
        if try_driver "$cand" && inet_apontar "$cand" && dl_conf_probe; then
            net_driver=$cand
            break
        fi
        echo "DRIVER-FALHOU driver=$cand (DL_CONF nao fechou)"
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
    net_console "SEM-DRIVER: nenhum driver validou o DL_CONF"
    exit 1
fi
echo "$net_driver" >/var/run/girotron-net.driver
echo "driver=$net_driver VALIDADO (DL_CONF ok)"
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
        dhcpd &
        dhcp_pid=$!
        echo "$dhcp_pid" >/var/run/girotron-dhcp.pid
        echo "dhcpd lancado (pid $dhcp_pid)"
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
    net_console "SEM-IP driver=$net_driver modo=$net_mode (sem endereco)"
    # 2026-12-21 (S43): o inet ficou preso no ioctl (o driver nao corresponde
    # a' placa) e o marcador `girotron-inet.started` impedia um pedido
    # seguinte de voltar a subir o inet -- o operador repetia `inet` e nada
    # mudava. Limpa-se o marcador e derrubam-se os servicos, para o proximo
    # pedido comecar do zero.
    rm -f /var/run/girotron-inet.started 2>/dev/null
    bounded 2 /bin/service down inet >/dev/null 2>&1 || :
    bounded 2 /bin/service down "$net_driver" >/dev/null 2>&1 || :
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
if [ -n "$gw" ]; then
    if bounded 6 ping -c 1 "$gw" >/var/run/girotron-ping.log 2>&1; then
        ping_ok=gw
    fi
fi
if [ "$ping_ok" != "nao" ] &&
        bounded 6 ping -c 1 8.8.8.8 >/var/run/girotron-ping.log 2>&1; then
    ping_ok=internet
fi
echo "conectividade: $ping_ok (gw=${gw:-desconhecido})"
echo "CONFIGURADO driver=$net_driver ip=$net_ip internet=$ping_ok" >"$net_status"
net_console "CONFIGURADO ip=$net_ip internet=$ping_ok"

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