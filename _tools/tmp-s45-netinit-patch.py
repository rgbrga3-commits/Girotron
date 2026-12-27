#!/usr/bin/env python3
"""S45 (2026-12-23): correcao do netinit -- "A-LIGAR" eterno / SEM-IP com o
driver errado.

1. LOCK OBSOLETO: o netinit grava o seu PID em /var/run/girotron-net.pid; se o
   lock existir e o PID ja' nao existir, o lock e' removido e o pedido segue.
   (Sem ficheiro de PID mantem-se o comportamento conservador: nao se mexe.)
2. PROGRESSO: net_progress() publica "A-LIGAR <passo>" no
   /var/run/girotron-net.status (o desktop classifica A-LIGAR* como amarelo) e
   ecoa no serial, para o operador ver em que passo esta'.
3. PROVA DO DRIVER: cada candidato so' fica escolhido se o DL_CONF FECHAR
   (inet_apontar + dl_conf_probe); se o `ifconfig -I /dev/ip0` ficar preso no
   ioctl, derruba-se (inet + driver) e passa-se ao candidato seguinte.

Mantem as strings que os testes de _tools/tests/test_girotron_netinit.py
verificam (try_driver, 0|16), for cand in rtl8169 ..., try_driver "$drv",
if ! bounded 8 /bin/service -c up /service/inet, etc.).
"""
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
P = ROOT / "minix/releasetools/girotron-netinit.sh"

NET_PROGRESS = r'''# 2026-12-23 (S45): PROGRESSO VISIVEL.  O operador via so' "A-LIGAR" durante
# ~1 minuto sem saber em que passo o netinit estava (ou se estava pendurado).
# Cada passo publica "A-LIGAR <passo>" no /var/run/girotron-net.status (o
# desktop classifica A-LIGAR* como amarelo) e ecoa no serial.  O estado final
# (CONFIGURADO / SEM-IP / ...) continua a ser escrito pelos passos seguintes.
net_progress()
{
    echo "A-LIGAR $*" >"$net_status" 2>/dev/null
    net_console "$*"
}
'''

LOCK_OLD = r'''# mkdir is atomic: repeated clicks must not run competing service commands.
net_lock=/var/run/girotron-net.lock
if ! mkdir "$net_lock" 2>/dev/null; then
    echo "ativacao ja em curso (ou lock pendente); consulte $net_log"
    exit 1
fi
trap 'rmdir "$net_lock" 2>/dev/null' 0
trap 'exit 1' 1 2 15
'''

LOCK_NEW = r'''# mkdir is atomic: repeated clicks must not run competing service commands.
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
'''

DRV_NEW = r'''# 2026-12-23 (S45): ESCOLHA DO DRIVER COM PROVA DE DL_CONF.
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
    rm -f /var/run/girotron-inet.started 2>/dev/null
    bounded 2 /bin/service down inet >/dev/null 2>&1 || :
    bounded 2 /bin/service down "$1" >/dev/null 2>&1 || :
}
'''

DRV_NEW += r'''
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
if [ -s /var/run/girotron-net-pci.log ]; then
    inv=
    while read -r pci_id pci_driver; do
        [ -n "$pci_id" ] || continue
        [ -n "$pci_driver" ] || continue
        if grep -qi "$pci_id" /var/run/girotron-net-pci.log 2>/dev/null; then
            inv=$pci_driver
            break
        fi
    done </etc/girotron-net-pci
    [ -n "$inv" ] && drv=$inv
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
'''


def main():
    text = P.read_bytes().decode("utf-8")
    original = text

    # 1. net_progress depois do net_console().
    i = text.index("net_console()")
    j = text.index(">/dev/tty00 2>/dev/null ) &", i)
    k = text.index("}\n", j) + 2
    text = text[:k] + NET_PROGRESS + text[k:]

    # 2. lock.
    if text.count(LOCK_OLD) != 1:
        print("lock antigo nao encontrado (count=%d)" % text.count(LOCK_OLD))
        return 1
    text = text.replace(LOCK_OLD, LOCK_NEW)

    # 3. bloco do driver (de `if [ -r /var/run/girotron-net.driver ]` ate' ao
    #    `net_console "inet ativo com $net_driver"`).
    start = text.index('if [ -r /var/run/girotron-net.driver ]; then\n    net_driver=$(cat')
    fim = 'net_console "inet ativo com $net_driver"\n'
    end = text.index(fim) + len(fim)
    text = text[:start] + DRV_NEW + text[end:]

    # 4. progresso no bloco do DHCP.
    alvo = "    net_ip=\n    tries=0\n"
    if text.count(alvo) != 1:
        print("trecho do DHCP nao encontrado (count=%d)" % text.count(alvo))
        return 1
    text = text.replace(alvo, '    net_ip=\n    net_progress "dhcp"\n    tries=0\n')

    if text == original:
        print("nada mudou")
        return 1
    P.write_bytes(text.encode("utf-8"))
    print("netinit actualizado:", len(text), "bytes")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
