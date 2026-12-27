"""Test netinit guards in isolation; no real network/service commands run."""
from pathlib import Path
import os
import subprocess
import tempfile
import time
import unittest

ROOT = Path(__file__).resolve().parents[2]
SOURCE = ROOT / "minix/releasetools/girotron-netinit.sh"


class NetinitTests(unittest.TestCase):
    def run_guard(self, config="", locked=False, request=True, test_mode=False):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            run = root / "var/run"
            run.mkdir(parents=True)
            (run / "girotron-netcfg").write_text(config)
            if locked:
                (run / "girotron-net.lock").mkdir()
                (run / "girotron-net.status").write_text("EXISTENTE\n")
            # Stop before any driver command; only the actual guard is tested.
            script = SOURCE.read_text().split("# 1. driver")[0]
            script = script.replace("/var/run/", str(run) + "/")
            path = root / "netinit.sh"
            path.write_text(script)
            env = dict(os.environ)
            env.pop("GIROTRON_NET_REQUEST", None)
            env.pop("GIROTRON_NET_TEST", None)
            if request:
                env["GIROTRON_NET_REQUEST"] = "1"
            if test_mode:
                env["GIROTRON_NET_TEST"] = "1"
            result = subprocess.run(["sh", str(path)], timeout=5,
                                    capture_output=True, env=env)
            status = run / "girotron-net.status"
            return (result.returncode,
                    status.read_text() if status.exists() else "",
                    (run / "girotron-net.lock").exists())

    def test_dhcp_default(self):
        code, status, locked = self.run_guard()
        self.assertEqual(code, 0)
        self.assertEqual(status.strip(), "A-LIGAR")
        self.assertFalse(locked)

    def test_static_valid(self):
        code, status, locked = self.run_guard(
            "MODO=estatico\nIP=192.168.1.20\nMASCARA=255.255.255.0\n"
            "GATEWAY=192.168.1.1\n")
        self.assertEqual(code, 0)
        self.assertFalse(locked)

    def test_invalid_config(self):
        for config in ("MODO=outro\n", "MODO=estatico\nIP=999.1.1.1\n",
                       "MODO=estatico\nIP=1.2.3\n",
                       "MODO=estatico\nIP=1.2.3.4\nGATEWAY=x\n"):
            with self.subTest(config=config):
                code, status, locked = self.run_guard(config)
                self.assertEqual(code, 1)
                self.assertIn("CONFIG-INVALIDA", status)
                self.assertFalse(locked)

    def test_duplicate_preserves_status(self):
        code, status, locked = self.run_guard(locked=True)
        self.assertEqual(code, 1)
        self.assertEqual(status.strip(), "EXISTENTE")
        self.assertTrue(locked)

    def test_ai_netd_requires_explicit_valid_role(self):
        source = SOURCE.read_text()
        self.assertIn('[ -n "$role" ] || role=off', source)
        self.assertIn("master|slave|off)", source)
        self.assertIn('if [ "$role" != off ]; then', source)

    def test_automatic_boot_activation_is_refused(self):
        """POLITICA 2026-12-20: sem pedido explicito a rede nao arranca (o
        bloco girotron_net_auto do rc.local ficava a ativa-la no arranque)."""
        code, status, locked = self.run_guard(request=False)
        self.assertEqual(code, 0)
        self.assertIn("DESATIVADA", status)
        self.assertFalse(locked)
        code, status, locked = self.run_guard(request=False, test_mode=True)
        self.assertEqual(status.strip(), "A-LIGAR")
        self.assertFalse(locked)

    def test_guard_comes_before_the_lock_and_the_driver_probe(self):
        source = SOURCE.read_text()
        guard = source.index("GIROTRON_NET_REQUEST:-0")
        lock = source.index('net_lock=/var/run/girotron-net.lock')
        driver = source.index("# 1. driver")
        self.assertLess(guard, lock)
        self.assertLess(lock, driver)

    def test_no_procfs_mount_and_short_timeouts(self):
        """2026-12-20: `inet` no console deixava o rato lento -- o netinit
        montava o procfs e tentava 4 drivers com 12 s de tecto cada. Isso e'
        IPC no VFS/RS (servidores unicos). Agora: sem procfs, sem esperas e
        com tecto de 4 s, com o Realtek do HP em primeiro lugar."""
        source = SOURCE.read_text()
        # So' as linhas de COMANDO (os comentarios explicam o que foi removido).
        commands = "\n".join(
            line for line in source.splitlines()
            if not line.lstrip().startswith("#"))
        self.assertNotIn("mount -t procfs", commands)
        self.assertNotIn("service -c up /service/procfs", commands)
        self.assertNotIn("pci_wait", commands)
        # GT-S59 (2026-12-26): o bcm5762 (Broadcom BCM5762 do HP, 14e4:1687)
        # entra em 2.o lugar, logo a seguir ao rtl8169 e antes do e1000.
        self.assertIn("for cand in rtl8169 bcm5762 e1000 rtl8139 virtio_net",
                      commands)
        # S47: o `up` do driver passou a ser o do upstream (sem `-c`, com
        # `-period 5HZ`); o tecto de 4 s subiu para 12 s.  S56 usa
        # `bounded 4 /bin/service down inet` e `bounded 4 ... up /service/log`
        # (servicos pequenos, fora do caminho dos drivers): o que nao pode
        # voltar e' o `up` do DRIVER com 4 s.
        self.assertNotIn('bounded 4 /bin/service up "/service/$cand"',
            commands)
        self.assertNotIn('bounded 4 /bin/service -c up "/service/$cand"',
            commands)
        self.assertIn('if bounded 12 /bin/service up "/service/$cand"',
            commands)
        self.assertIn('-period 5HZ', commands)
        # O driver do inventario passa pelo mesmo try_driver (2026-12-21);
        # desde o S50 passa por `candidato_com_repeticao` (que chama
        # `tentar_candidato` -> `try_driver`).
        self.assertIn('candidato_com_repeticao "$drv"', commands)
        # S50: o `inet` sobe SEM `-c` (RSS_COPY) e com ate' 3 tentativas --
        # ver test_s50_inet_without_c_and_with_retries.
        self.assertIn("bounded 8 /bin/service up /service/inet -dev /dev/ip",
            commands)
        self.assertNotIn("service -c up /service/inet", commands)
        # O `bounded` nao pode dormir entre TERM e KILL (segundo extra no VFS).
        self.assertNotIn("sleep 1\n        kill -KILL", commands)

    def test_bounded_reads_the_status_from_a_file_not_from_wait(self):
        """2026-12-21 (S43): no ash do MINIX o `wait` NAO devolve o status em
        `$?` (medido: `wait "$pid"; echo "status=$?"` imprime `status=`).
        Com `result=$?` o `return "$result"` ficava vazio, o ash respondia
        "Illegal number" e TODOS os drivers davam exit=127 -> PCI-INDISPONIVEL
        mesmo com a placa certa. O status passa a ser escrito pelo filho."""
        source = SOURCE.read_text()
        self.assertIn('( "$@"; echo "$?" >"$bounded_status" ) &', source)
        self.assertIn('bounded_status=/tmp/girotron-bounded.$$', source)
        self.assertIn('result=$(cat "$bounded_status"', source)
        self.assertNotIn('wait "$command_pid"', source)
        # O tecto e' verificado no proprio shell: ao fim de `limit` segue.
        self.assertIn("result=124", source)

    def test_exit_215_is_not_an_active_driver(self):
        """215 = "specified endpoint is not alive": o servico morreu. Aceitar
        215 escolhia o rtl8169 num QEMU com e1000 e o inet ficava preso."""
        source = SOURCE.read_text()
        self.assertIn("try_driver()", source)
        self.assertIn("    0|16)", source)
        self.assertNotIn("0|16|215", source)
        self.assertIn('net_console "driver $cand activo"', source)

    def test_netinit_publishes_progress_to_the_serial(self):
        """O eco vai para /dev/tty00 (o mesmo canal do terminal_echo do
        rc.local): sem isto o operador so' ve' "A-LIGAR" no icone."""
        source = SOURCE.read_text()
        self.assertIn("net_console()", source)
        self.assertIn("/dev/tty00", source)
        self.assertIn('net_console "a ligar (pedido explicito)', source)
        self.assertIn('net_console "SEM-IP driver=$net_driver', source)
        self.assertIn('net_console "CONFIGURADO ip=$net_ip', source)

    def test_ifconfig_never_blocks_the_script(self):
        """O `ifconfig -I /dev/ip0` corre em segundo plano com tecto: com o
        driver errado o ioctl fica preso e um ifconfig sincrono prendia o
        netinit no estado "A-LIGAR" para sempre."""
        source = SOURCE.read_text()
        self.assertIn("ifconfig -I /dev/ip0 >/var/run/girotron-ifconfig.log "
                      "2>&1 &", source)
        self.assertIn('kill -KILL "$ifconfig_pid"', source)
        self.assertIn('rm -f /var/run/girotron-inet.started', source)
        self.assertIn('bounded 2 /bin/service down inet', source)


    def test_stale_lock_with_dead_pid_is_removed(self):
        """2026-12-23 (S45): o netinit grava o seu PID no lock.  Se o lock
        ficou de uma tentativa morta (PID inexistente) o pedido seguinte tem de
        o remover e seguir -- era este o "A-LIGAR" eterno: todos os `rede`
        respondiam "ativacao ja em curso" e o estado nunca saia de A-LIGAR."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            run = root / "var/run"
            run.mkdir(parents=True)
            (run / "girotron-netcfg").write_text("")
            (run / "girotron-net.lock").mkdir()
            (run / "girotron-net.pid").write_text("999999\n")
            script = SOURCE.read_text().split("# 1. driver")[0]
            script = script.replace("/var/run/", str(run) + "/")
            path = root / "netinit.sh"
            path.write_text(script)
            env = dict(os.environ)
            env.pop("GIROTRON_NET_TEST", None)
            env["GIROTRON_NET_REQUEST"] = "1"
            result = subprocess.run(["sh", str(path)], timeout=5,
                                    capture_output=True, env=env)
            status = run / "girotron-net.status"
            self.assertEqual(result.returncode, 0)
            self.assertEqual(status.read_text().strip(), "A-LIGAR")
            self.assertFalse((run / "girotron-net.lock").exists())
            self.assertFalse((run / "girotron-net.pid").exists())

    def test_driver_needs_dl_conf_proof(self):
        """2026-12-23 (S45): o 0/16 do `service -c up` so' diz que o servico
        ANUNCIOU (os drivers de rede anunciam-se sem tocar no hardware); o
        driver so' fica escolhido se o DL_CONF fechar (inet_apontar +
        dl_conf_probe)."""
        source = SOURCE.read_text()
        self.assertIn("inet_apontar()", source)
        self.assertIn("dl_conf_probe()", source)
        self.assertIn("derrubar_driver()", source)
        # S50: os tres passos passaram a `tentar_candidato` (diz QUAL falhou) e
        # os dois lacos chamam `candidato_com_repeticao`.
        self.assertIn("tentar_candidato()", source)
        self.assertIn('try_driver "$1" || return 1', source)
        self.assertIn('inet_apontar "$1" || return 1', source)
        # GT-S58 (2026-12-26): o candidato passa a ser argumento do
        # dl_conf_probe (conta_sem_placa precisa do nome do driver para contar
        # as marcas de "sem placa" dele).  O contrato mantem-se: e'
        # tentar_candidato que chama a prova do DL_CONF.
        self.assertIn('dl_conf_probe "$1" || return 1', source)
        self.assertIn('if candidato_com_repeticao "$drv"; then', source)
        self.assertIn('if candidato_com_repeticao "$cand"; then', source)
        # GT-S59: a lista cega passou a 5 candidatos (bcm5762 em 2.o).
        self.assertIn('net_progress "driver $cand ($i/5)"', source)
        self.assertIn('echo "A-LIGAR $*" >"$net_status"', source)

    def test_dl_conf_proof_uses_hostaddr_ethstat(self):
        """2026-12-23 (S46): o `ifconfig -I /dev/ip0` NAO prova o DL_CONF --
        usa O_NONBLOCK no NWIOGIPCONF (commands/ifconfig/ifconfig.c,
        get_ipconf) e responde "Host address not set" mesmo com o inet em
        limbo.  O inet fica em limbo quando o DL_CONF responde ENXIO ou nunca
        responde (net/inet/generic/eth.c: NWIOGETHSTAT suspende enquanto
        EPF_GOT_ADDR = 0; mnx_eth.c: DL_CONF com erro fica "in limbo"), logo o
        rtl8169 (1.o da lista cega) era aceite sem placa.  A prova e' o
        NWIOGETHSTAT sobre /dev/eth0 -- `hostaddr -e -E /dev/eth0`, o mesmo
        ioctl que o dhcpd faz no opendev(FT_ETHERNET)."""
        source = SOURCE.read_text()
        self.assertIn("/usr/bin/hostaddr -e -E /dev/eth0", source)
        self.assertIn("DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT",
                      source)
        self.assertIn("probe_line=$(head -n 1 /tmp/girotron-drvprobe.log",
                      source)
        probe = source.split("dl_conf_probe()")[1].split("\n}")[0]
        self.assertNotIn("ifconfig", probe)

    def test_driver_up_logs_the_service_output_and_survives_a_timeout(self):
        """2026-12-24 (S47): no HP (sonda de 01:03) o `service -c up` do
        rtl8169 nao deixou UMA linha no log e os restantes candidatos davam
        `exit=1`/`exit=22` sem explicacao -- a saida do `service` ia para
        /dev/null e a do `bounded` tambem.  Agora:
          - a saida do `service` vai para /tmp/girotron-service.$$ e as
            primeiras linhas para o log (o erro do parse_config/system.conf
            ou a resposta do RS aparecem);
          - ha' um eco ANTES do `up` e outro DEPOIS (nenhum caminho mudo);
          - o tecto e' 12 s e um 124 (tecto) NAO descarta o candidato: o RS ja'
            lancou o driver e o DL_CONF e' que decide;
          - falha rapida -> 2.a tentativa com `-c` (RSS_COPY), o caminho do S46.
        """
        source = SOURCE.read_text()
        self.assertIn("svc_log=/tmp/girotron-service.$$", source)
        self.assertIn('head -n 3 "$svc_log"', source)
        self.assertIn('echo "up $cand: /bin/service up /service/$cand', source)
        self.assertIn("2.a tentativa com -c (RSS_COPY)", source)
        self.assertIn("    124)", source)
        self.assertIn("sem resposta do RS em 12s", source)
        self.assertIn("nao existe ou nao e' executavel", source)
        # A prova do DL_CONF passou de 10 s para 15 s (S47) e para 20 s (S56):
        # o driver pode ainda estar a inicializar quando o `up` estoura o tecto.
        probe = source.split("dl_conf_probe()")[1].split("\n}")[0]
        self.assertIn('while [ "$probe_i" -lt 20 ]', probe)

    def test_dhcpd_debug_and_stop_on_sem_ip(self):
        """2026-12-23 (S46): o dhcpd passa a correr com `-d1` (o que faz fica
        no /var/run/girotron-net.log) e e' morto no ramo SEM-IP -- sem DL_CONF
        ficava em loop infinito (open(/dev/eth0) + NWIOGETHSTAT suspenso +
        EINTR do alarm(1), a cada ~3 s) a competir com o VFS/RS."""
        source = SOURCE.read_text()
        self.assertIn("dhcpd -d1 &", source)
        sem_ip = source.split('if [ -z "$net_ip" ]; then')[1].split("exit 1")[0]
        self.assertIn('kill -KILL "$dhcp_pid"', sem_ip)

    def test_s48_driver_messages_and_candidate_summary(self):
        """S48 (2026-12-24): o `printf` de um driver de rede chega ao
        /var/log/messages (provado no QEMU com o e1000), mas o netinit nunca
        o lia -- no HP ficava-se sem saber se o rtl8169 nao achou a placa ou
        se ficou preso no init.  Agora: (a) `mensagens_rede` filtra as linhas
        dos drivers; (b) o `derrubar_driver` mostra o exit do `service down`
        e essas linhas; (c) o log acaba com `RESUMO:<cand>=OK|nao(up=N)` (a
        sonda so' mostra os ultimos 1536 bytes do log)."""
        source = SOURCE.read_text()
        self.assertIn("mensagens_rede()", source)
        self.assertIn("/usr/bin/tail -n 120 /var/log/messages", source)
        self.assertIn("-e '/denied request/p'", source)
        self.assertIn("-e '/couldn.t exit/p' -e '/RS: /p' -e '/panic/p'", source)
        # derrubar_driver: exit do down + mensagens
        derr = source.split("derrubar_driver()")[1].split("\n}")[0]
        self.assertIn('down_exit=$?', derr)
        self.assertIn('echo "derrubar $1: service down ${1}_0 exit=$down_exit"',
            derr)
        self.assertIn("m=$(mensagens_rede 5)", derr)
        # resumo por candidato, nos dois lacos
        self.assertIn('resumo="$resumo $drv=OK"', source)
        self.assertIn('resumo="$resumo $cand=nao($passo_falhou=$cand_exit)"',
            source)
        self.assertIn('echo "RESUMO:$resumo"', source)
        # o resumo sai depois do VALIDADO e no ramo SEM-DRIVER (fim do log)
        val = source.split('echo "driver=$net_driver VALIDADO')[1]
        self.assertIn('echo "RESUMO:$resumo"', val.split("\n")[1])
        # o ramo SEM-DRIVER tambem fecha com o resumo e as mensagens
        sem = source.split('echo "SEM-DRIVER: nenhum driver ethernet passou')[1] \
            .split("exit 1")[0]
        self.assertIn('echo "RESUMO:$resumo"', sem)
        self.assertIn("mensagens_rede 8", sem)


    def test_s50_inet_without_c_and_with_retries(self):
        """S50 (2026-12-24): a sonda do HP (`x:/sonda-1.md`, 18:46, depois do
        `rede`) mostrou o `inet` a NAO subir:

          /service/inet: Invalid argument
          /bin/service: couldn't get stat binary
          /etc/girotron-netinit: cannot create /tmp/girotron-bounded.864: error 22
          comando: /bin/service -c up /service/inet -dev /dev/ip tempo esgotado (8s)

        O `stat("/service/inet")` do proprio `service` recebeu EINVAL do VFS
        (`servers/vfs/utility.c: fetch_name()` converte qualquer falha do
        `sys_datacopy_wrapper` em EINVAL) -- e' o sistema, nao o driver.  O
        `inet_apontar` passa a subir o inet SEM `-c` (RSS_COPY: o RS le o
        ficheiro inteiro, 464 KB, pelo VFS) e com ate' 3 tentativas.

        S56 (2026-12-25): 16 (EBUSY) deixou de ser sucesso -- o inet le o
        /etc/inet.conf SO' no arranque, logo um 16 e' o inet da tentativa
        ANTERIOR (outro driver) e o DL_CONF do candidato novo nunca sai.
        Agora derruba-se (service down + 3 s) e sobe-se outra vez.
        """
        source = SOURCE.read_text()
        inet = source.split("inet_apontar()")[1].split("\n}\n")[0]
        self.assertIn("bounded 8 /bin/service up /service/inet -dev /dev/ip",
                      inet)
        self.assertNotIn("-c up /service/inet", inet)
        self.assertIn('tentativa=1', inet)
        self.assertIn('while [ "$tentativa" -le 6 ]; do', inet)
        self.assertIn("        16)", inet)
        self.assertIn("inet ja' estava a correr (16): a derrubar para aplicar",
                      inet)
        self.assertIn('bounded 4 /bin/service down inet', inet)
        self.assertIn('inet depois do down: exit=$inet_rc ($inet_drv)', inet)
        self.assertIn('inet_rc=$?', inet)
        self.assertIn('INET-TENTATIVA $tentativa/6 falhou', inet)
        self.assertIn('sleep 2', inet)
        self.assertIn('INET-FALHOU: o inet nao subiu com $inet_drv (6 tentativas',
                      inet)
        self.assertIn('inet ativo com $inet_drv (tentativa $tentativa)', inet)
        self.assertIn("cand_exit=$inet_rc", inet)

    def test_s50_verdict_names_the_failed_step(self):
        """S50: o log dizia sempre `DRIVER-FALHOU ... (DL_CONF nao fechou)`
        mesmo quando o que falhou foi o `inet` (o `dl_conf_probe` nem chegava
        a correr).  Agora o veredicto e' `nao(<passo>=<exit>)` com
        passo = up | inet | dl, e um falhanco no `inet` repete o MESMO
        candidato uma vez (no HP falhou nos tres)."""
        source = SOURCE.read_text()
        self.assertIn("candidato_com_repeticao()", source)
        self.assertIn('if [ "$passo_falhou" != inet ] || [ "$tent" -ge 2 ]; then',
                      source)
        self.assertIn('echo "candidato $1: o inet falhou (tentativa $tent/2); repetir"',
                      source)
        self.assertIn('resumo="$resumo $drv=nao($passo_falhou=$cand_exit)"',
                      source)
        self.assertIn('resumo="$resumo $cand=nao($passo_falhou=$cand_exit)"',
                      source)
        self.assertIn('echo "DRIVER-FALHOU driver=$cand ($passo_falhou falhou, exit=$cand_exit)"',
                      source)
        # o `passo_falhou` e' posto em cada passo do candidato
        cand = source.split("tentar_candidato()")[1].split("\n}\n")[0]
        self.assertIn("passo_falhou=up", cand)
        self.assertIn("passo_falhou=inet", cand)
        self.assertIn("passo_falhou=dl", cand)

    def test_s50_bounded_does_not_wait_for_the_ceiling_when_child_died(self):
        """S50: no HP o `bounded` nao recebia o status do filho (o `echo $?`
        do subshell falhava com EINVAL a criar /tmp/girotron-bounded.<pid>) e
        ficava os `limit` segundos todos (8 s por candidato) para depois mandar
        SIGKILL a um pid ja' morto.  Agora verifica `kill -0` e sai com 125
        ("correu, mas o exit nao chegou"); o 125 nao dispara a 2.a tentativa
        com `-c`.
        """
        source = SOURCE.read_text()
        bnd = source.split("bounded()")[1].split("\n}\n")[0]
        self.assertIn('if ! kill -0 "$command_pid" 2>/dev/null; then', bnd)
        self.assertIn("result=124", bnd)
        self.assertIn("result=125", bnd)
        self.assertIn("terminou sem status (VFS EINVAL?); sem esperar o tecto",
                      bnd)
        # GT-S60: o 125/124 saem do laco de tentativas do driver; o resto
        # repete com -c.  GT-S61 separou o 0|16 do 124|125: o exit=0 so' conta
        # como driver activo se o rasto/driver_tem_rasto confirmar.
        self.assertIn('while [ "$up_tent" -le 4 ]; do', source)
        self.assertIn("        0|16)", source)
        self.assertIn("        124|125)", source)

    def test_s60_netinit_survives_the_vfs_einval_and_a_stale_lock(self):
        """GT-S60 (2026-12-27): a sonda do HP (imagem S59) mostrou o `service`
        a morrer com `no passwd file entry for 'service'` (getpwnam a levar o
        EINVAL do VFS) e o `sh` do netinit a DESAPARECER sem correr o trap: o
        /var/run/girotron-net.lock ficava para tras e o desktop recusava todos
        os `rede` (estado preso em "A-LIGAR driver bcm5762 (2/5)").  Agora:
          - `try_driver` repete o `up` ate' 4 vezes (1.a sem `-c`);
          - `inet_apontar` tem 6 tentativas com 2 s e aceita o 16 de um inet
            que ele proprio subiu (`inet_nosso`);
          - um filho guardiao tira o lock (e publica um estado honesto) quando
            o netinit morre sem trap.
        """
        source = SOURCE.read_text()
        self.assertIn("GT-S60", source)
        # o guardiao: espera que o pid do netinit desapareca, confirma que o
        # lock ainda e' dele e so' entao o tira.
        self.assertIn("net_pid=$$", source)
        self.assertIn('while kill -0 "$net_pid" 2>/dev/null; do sleep 2; done',
                      source)
        self.assertIn('if [ "$(cat "$net_lock_pid" 2>/dev/null)" = "$net_pid" ]; then',
                      source)
        self.assertIn('echo "A-LIGAR? netinit (pid $net_pid) morreu sem terminar; ver $net_log"',
                      source)
        self.assertIn("guardiao: netinit (pid $net_pid) morreu sem trap; lock removido",
                      source)
        # o guardiao e' lancado depois do trap (o trap normal continua a ser o
        # caminho de saida limpo) e antes de qualquer driver.
        self.assertLess(source.index("net_pid=$$"),
                        source.index("# 1. driver"))
        self.assertLess(source.index("trap 'exit 1' 1 2 15"),
                        source.index("net_pid=$$"))
        # o 16 de um inet subido aqui e' sucesso (nao se mata um inet que ja'
        # leu o inet.conf novo)
        inet = source.split("inet_apontar()")[1].split("\n}\n")[0]
        self.assertIn("inet_nosso=0", inet)
        self.assertIn('echo "inet ja\' a correr e foi subido por este netinit (16): ok"',
                      inet)
        self.assertIn("inet_rc=0", inet)
        self.assertIn("(VFS EINVAL?)", inet)
        # o rasto do EINVAL do VM/VFS passa a ser filtrado no log
        self.assertIn("-e '/pagefault/p'", source)
        self.assertIn("-e '/sem memoria/p'", source)

    def test_s60_guardian_releases_the_lock_after_a_killed_netinit(self):
        """Comportamento do guardiao: um netinit que morre sem trap (SIGKILL,
        aqui) deixa o lock; o guardiao tem de o tirar e publicar o estado."""
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            run = root / "var/run"
            run.mkdir(parents=True)
            (run / "girotron-netcfg").write_text("")
            script = SOURCE.read_text().split("# 1. driver")[0]
            script = script.replace("/var/run/", str(run) + "/")
            # o script sem a parte dos drivers termina sozinho: acrescenta-se
            # um `sleep 30` no fim para o filho ser morto (como o SIGSEGV do
            # HP) com o lock na mao.
            script += "\nsleep 30\n"
            path = root / "netinit.sh"
            path.write_text(script)
            env = dict(os.environ)
            env.pop("GIROTRON_NET_TEST", None)
            env["GIROTRON_NET_REQUEST"] = "1"
            proc = subprocess.Popen(["sh", str(path)], cwd=str(root),
                                    env=env, stdout=subprocess.DEVNULL,
                                    stderr=subprocess.DEVNULL)
            lock = run / "girotron-net.lock"
            pid_file = run / "girotron-net.pid"
            status_file = run / "girotron-net.status"
            deadline = time.time() + 10
            while time.time() < deadline and not status_file.exists():
                time.sleep(0.1)
            self.assertTrue(lock.is_dir(), "o netinit nao criou o lock")
            self.assertTrue(pid_file.exists(), "o netinit nao gravou o pid")
            self.assertTrue(status_file.exists(), "o netinit nao publicou estado")
            proc.kill()          # morte sem trap (o SIGSEGV do VM, no HP)
            proc.wait(timeout=5)
            status = ""
            deadline = time.time() + 10
            while time.time() < deadline:
                if status_file.exists():
                    status = status_file.read_text().strip()
                    if status.startswith("A-LIGAR?"):
                        break
                time.sleep(0.2)
            self.assertFalse(lock.exists(),
                "o guardiao nao removeu o lock de um netinit morto")
            self.assertFalse(pid_file.exists(),
                "o guardiao nao apagou o /var/run/girotron-net.pid")
            self.assertTrue(status.startswith("A-LIGAR?"),
                "estado deveria dizer que o netinit morreu: %r" % status)

    def test_s51_devmand_is_relaunched_when_the_pid_is_dead(self):
        """S51 (2026-12-25): o `devmand` NAO e' um servico do `service` -- e'
        o rc.local que o lanca (`/bin/sh /etc/girotron-devmand-run &`,
        rc.local:1254).  A sonda do HP mostrou-o a morrer durante o `rede`
        (`could not open event file /sys/events` -> o mesmo EINVAL do VFS do
        `inet`) e a desaparecer do `procs`: o teclado/rato USB ficam sem
        gestor.  O netinit passa a repor o devmand UMA vez, e so' se o
        /sys/events for legivel."""
        source = SOURCE.read_text()
        self.assertIn("repor_devmand()", source)
        func = source.split("repor_devmand()")[1].split("\n}\n")[0]
        self.assertIn("/var/run/devmand.pid", func)
        self.assertIn('kill -0 "$dv_pid"', func)
        self.assertIn('/bin/sh /etc/girotron-devmand-run >/dev/null 2>&1 &',
                      func)
        self.assertIn('[ ! -r /sys/events ]', func)
        self.assertIn("devmand vivo (pid=$dv_pid); nada a repor", func)
        self.assertIn("reposicao adiada", func)
        self.assertIn("devmand morto (pid=${dv_pid:-ausente}); a repor (1 tentativa)",
                      func)
        self.assertIn("devmand reposto (pid=$dv_pid)", func)
        self.assertIn("devmand NAO reposto", func)
        self.assertNotIn("service up /service/devmand", func)
        # a chamada fica antes do primeiro candidato de driver
        self.assertLess(source.index("\nrepor_devmand\n"),
                        source.index("# 1a. o candidato conhecido"))

    def run_repor_devmand(self, devmand_pid, have_events=True,
                          runner_writes_pid=True):
        """Corre SO' o `repor_devmand` num sandbox (caminhos reescritos)."""
        source = SOURCE.read_text()
        body = "repor_devmand()" + source.split("repor_devmand()")[1] \
            .split("\n}\n")[0] + "\n}\n"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            run = root / "var/run"
            etc = root / "etc"
            sysdir = root / "sys"
            usrbin = root / "usr/bin"
            for d in (run, etc, sysdir, usrbin):
                d.mkdir(parents=True)
            pidfile = run / "devmand.pid"
            if devmand_pid is not None:
                pidfile.write_text("%d\n" % devmand_pid)
            if have_events:
                (sysdir / "events").write_text("")
            (usrbin / "devmand").write_text("#!/bin/sh\n")
            os.chmod(str(usrbin / "devmand"), 0o755)
            lines = ["#!/bin/sh"]
            if runner_writes_pid:
                lines.append("echo $$ > %s" % pidfile)
            lines.append("exec sleep 30")
            runner = etc / "girotron-devmand-run"
            runner.write_text("\n".join(lines) + "\n")
            os.chmod(str(runner), 0o755)
            script = "net_console() { echo \"CONSOLE $*\"; }\n"
            script += body
            script = script.replace("/var/run/", str(run) + "/")
            script = script.replace("/sys/events", str(sysdir / "events"))
            script = script.replace("/usr/bin/devmand", str(usrbin / "devmand"))
            script = script.replace("/etc/girotron-devmand-run", str(runner))
            script += "\nrepor_devmand\necho RC=$?\n"
            path = root / "repor.sh"
            path.write_text(script)
            result = subprocess.run(["sh", str(path)], timeout=20,
                                    capture_output=True, text=True)
            out = result.stdout + result.stderr
            # o `repor_devmand` lancado em background morre com o sandbox
            return out

    def test_s51_repor_devmand_alive_does_nothing(self):
        out = self.run_repor_devmand(os.getpid())
        self.assertIn("devmand vivo (pid=%d); nada a repor" % os.getpid(), out)
        self.assertIn("RC=0", out)
        self.assertNotIn("a repor (1 tentativa)", out)

    def test_s51_repor_devmand_relaunches_once(self):
        out = self.run_repor_devmand(None)
        self.assertIn("devmand morto (pid=ausente); a repor (1 tentativa)", out)
        self.assertIn("devmand reposto (pid=", out)
        self.assertIn("CONSOLE devmand reposto (pid=", out)
        self.assertIn("RC=0", out)

    def test_s51_repor_devmand_gives_up_without_sys_events(self):
        out = self.run_repor_devmand(None, have_events=False)
        self.assertIn("/sys/events ilegivel (EINVAL do VFS?); reposicao adiada",
                      out)
        self.assertIn("RC=1", out)
        self.assertNotIn("devmand reposto", out)

    def test_s56_repor_log_and_driver_trace(self):
        """S56 (2026-12-25): a sonda do HP (25-12 16:49, imagem S54F) mostrou

          RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0)
                  virtio_net=nao(dl=0)
          mensagens dos drivers (via /var/log/messages):        <- VAZIO

        No HP nao existia /var/log/messages: o rc.local ficava preso no `wait`
        do worker do boot-log USB e o /usr/etc/rc nunca chegava ao
        `up log -dev /dev/klog` nem ao `daemonize syslogd` (a lista de
        processos da sonda nao tinha log/syslogd/random/pty/uds/ipc).  Sem
        mensagens, os 4 `dl=0` nao diziam nada.  Agora:
          (a) `repor_log` garante /service/log + /usr/bin/syslogd quando o
              /var/log/messages falta (chamado depois do `repor_devmand`);
          (b) `mensagens_rede` diz que o ficheiro falta e aceita as maiusculas
              dos drivers ("RTL8169: ...") e as linhas do inet;
          (c) `rasto_driver` mostra o rasto do rtl8169
              (/var/run/girotron-rtl8169.log, GT-S56 no driver) no fim do log,
              no ramo SEM-DRIVER e depois do VALIDADO.
        """
        source = SOURCE.read_text()
        self.assertIn("repor_log()", source)
        self.assertIn('echo "log/syslogd presente (/var/log/messages legivel)"',
                      source)
        self.assertIn("/bin/service up /service/log -dev /dev/klog", source)
        self.assertIn("/usr/bin/syslogd >/dev/null 2>&1 &", source)
        self.assertIn("repor_devmand\n# GT-S56", source)
        self.assertIn("\nrepor_log\n", source)
        self.assertIn("(sem /var/log/messages: log/syslogd nao arrancaram",
                      source)
        self.assertIn("-e '/RTL8169/p'", source)
        self.assertIn("-e '/inet:/p'", source)
        self.assertIn("rasto_driver()", source)
        self.assertIn("/var/run/girotron-rtl8169.log", source)
        sem = source.split('echo "SEM-DRIVER: nenhum driver ethernet passou')[1] \
            .split("exit 1")[0]
        self.assertIn("mensagens_rede 8", sem)
        self.assertIn("rasto_driver", sem)
        val = source.split('echo "driver=$net_driver VALIDADO')[1]
        self.assertIn("rasto_driver", val.split("\n\n")[0])

    def test_s57_public_ping_without_gateway(self):
        """S57 (2026-12-25): no ensaio S57 (QEMU/e1000, imagem S56) o netinit

          rede: CONFIGURADO ip=10.0.2.15 internet=nao
          conectividade: nao (gw=desconhecido)
          estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao

        com o IP atribuido por DHCP.  Causa: o `netstat -rn` que devia dar o
        gateway NAO EXISTE nesta imagem (nem /sbin/netstat nem
        /usr/bin/netstat na RAM-root) e o ping ao endereco publico so' era
        feito depois de o ping ao gateway ter respondido -- por isso o
        `internet=` ficava em "nao" e o icone NET nunca passava a verde.
        Agora, sem gateway conhecido, tenta-se logo o endereco publico (o
        dhcpd anuncia o router ao inet por IRDP) e o ping usa o caminho
        absoluto /sbin/ping.
        """
        source = SOURCE.read_text()
        self.assertIn('if [ "$ping_ok" != "nao" ] || [ -z "$gw" ]; then', source)
        self.assertIn("for s57alvo in 8.8.8.8 8.8.8.8 1.1.1.1; do", source)
        self.assertIn("/sbin/ping -c 1", source)
        # o ping ao gateway tambem tem de usar o caminho absoluto
        bloco = source.split("4b. Prova de conectividade")[1] \
            .split('echo "conectividade:')[0]
        self.assertIn('/sbin/ping -c 1 -w 3 "$gw"', bloco)
        self.assertNotIn(" ping -c 1", bloco)

    def test_s57_late_proof_flips_the_status_to_green(self):
        """S57: no ensaio (qnet59) o ping ao 8.8.8.8 feito pelo netinit deu
        `1 packets transmitted, 0 packets received` e, 90 s depois, na mesma
        sessao, o mesmo ping respondeu (`64 bytes from 8.8.8.8 ... ttl=255`):
        o endereco existe antes de a rota por omissao existir (o dhcpd
        anuncia o router ao inet por IRDP).  Fica uma prova em segundo plano
        que sobe o estado a internet=internet -- mas so' se o estado ainda
        for o CONFIGURADO ... internet=nao deste script.
        """
        source = SOURCE.read_text()
        self.assertIn("# 4c. Prova tardia (GT-S57)", source)
        tardia = source.split("# 4c. Prova tardia (GT-S57)")[1]
        self.assertIn('if [ "$ping_ok" = "nao" ]; then', tardia)
        self.assertIn("case \"$atual\" in", tardia)
        self.assertIn("CONFIGURADO*internet=nao*) ;;", tardia)
        self.assertIn("internet=internet", tardia)
        self.assertIn("net_console \"CONFIGURADO ip=$net_ip internet=internet",
                      tardia)
        # o `-w 2`/`-w 3` evita o ping de 10 s do MINIX
        self.assertIn("/sbin/ping -c 1 -w 2 8.8.8.8", tardia)

    def test_s61_driver_up_needs_more_than_exit_zero(self):
        """GT-S61 (sonda do HP de 27-12 11:16, imagem S60): o `service up
        /service/bcm5762` escreveu `"<pkg>/bcm5762", line 1: parse error at ''`
        e o `bounded` deu exit=0 -> o netinit escreveu `driver=bcm5762
        anunciou-se (exit=0)` -- mas o driver NUNCA correu (rasto vazio, sem
        ACL no PCI) e o inet subiu para um driver inexistente.  Agora:
          - `service_falou_no_log` reconhece as marcas de parse/VFS na saida;
          - `driver_tem_rasto` exige `anunciado` no rasto (rtl8169/bcm5762);
          - `preparar_rasto <cand>` trunca o rasto desse candidato;
          - `-config /etc/system.conf.d/<cand>` (um `fopen` so').
        """
        source = SOURCE.read_text()
        self.assertIn("GT-S61", source)
        self.assertIn("service_falou_no_log()", source)
        falou = source.split("service_falou_no_log()")[1].split("\n}\n")[0]
        for marca in ("parse error", "Invalid argument", "no passwd",
                      "not found in", "couldn't get stat", "is a directory"):
            self.assertIn(marca, falou)
        self.assertIn("driver_tem_rasto()", source)
        rasto = source.split("driver_tem_rasto()")[1].split("\n}\n")[0]
        self.assertIn("rtl8169|bcm5762)", rasto)
        self.assertIn("grep -q 'anunciado'", rasto)
        prep = source.split("preparar_rasto()")[1].split("\n}\n")[0]
        self.assertIn(': >"/var/run/girotron-$1.log"', prep)
        self.assertIn('preparar_rasto "$1"', source)
        self.assertIn('cfg_opt="-config /etc/system.conf.d/$cand"', source)
        self.assertIn('-args instance=0 -period 5HZ $cfg_opt', source)
        try_blk = source.split("try_driver()")[1].split("\n}\n")[0]
        self.assertIn('if service_falou_no_log "$svc_log"; then', try_blk)
        self.assertIn('if driver_tem_rasto "$cand"; then', try_blk)
        self.assertIn("tentativa nao conta", try_blk)
        self.assertIn("nao arrancou); repetir", try_blk)
        inet = source.split("inet_apontar()")[1].split("\n}\n")[0]
        self.assertIn('if service_falou_no_log "$inet_log"; then', inet)
        self.assertIn("service(inet) disse:", inet)
        derruba = source.split("derrubar_driver()")[1].split("\n}\n")[0]
        self.assertIn('echo "rasto de $1 (/var/run/girotron-${1}.log):"',
                      derruba)

    def test_s61_bounded_ignores_a_directory_as_status(self):
        """GT-S61: no HP o `/tmp/girotron-bounded.902` era um DIRECTORIO: o
        `[ -s ]` dava verdadeiro e o `cat` lia o directorio (o `bounded`
        devolveu um status que nao era o do filho).  Agora o ficheiro de status
        e' unico por chamada (`$$.$bounded_seq`) e so' conta se for um ficheiro
        regular (`[ -f ]`)."""
        source = SOURCE.read_text()
        bnd = source.split("bounded()")[1].split("\n}\n")[0]
        self.assertIn("bounded_seq=$((bounded_seq + 1))", bnd)
        self.assertIn("bounded_status=/tmp/girotron-bounded.$$.$bounded_seq",
                      bnd)
        self.assertIn('[ -f "$bounded_status" ] && [ -s "$bounded_status" ]',
                      bnd)
        self.assertNotIn('if [ -s "$bounded_status" ]; then', bnd)

    def test_s61_service_falou_no_log_detects_the_hp_output(self):
        """Comportamento: a funcao real, extraida do netinit, contra a saida
        que o HP mostrou (parse error / Invalid argument / no passwd) e contra
        uma saida limpa."""
        source = SOURCE.read_text()
        funcao = "service_falou_no_log()" + \
            source.split("service_falou_no_log()")[1].split("\n}\n")[0] + "\n}\n"
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            for nome, texto in (
                    ("parse", '"/usr/pkg/etc/system.conf.d/bcm5762", line 1: '
                              "parse error at ''\n"),
                    ("invalido", '"/usr/pkg/etc/system.conf.d/inet", line 1: '
                                 "Invalid argument\n"),
                    ("passwd", "service: fatal error: no passwd file entry "
                               "for 'service'\n"),
                    ("stat", "/bin/service: couldn't get stat binary\n"),
                    ("limpo", ""),
                    ("ok", "service bcm5762: ok\n")):
                (root / nome).write_text(texto)
            script = root / "t.sh"
            script.write_text(
                "#!/bin/sh\n%s\n"
                "for f in parse invalido passwd stat limpo ok; do\n"
                "  if service_falou_no_log \"%s/$f\"; then echo \"$f=FALHOU\";\n"
                "  else echo \"$f=ok\"; fi\n"
                "done\n" % (funcao, str(root)))
            saida = subprocess.run(["sh", str(script)], capture_output=True,
                                   text=True, timeout=30).stdout
        self.assertIn("parse=FALHOU", saida)
        self.assertIn("invalido=FALHOU", saida)
        self.assertIn("passwd=FALHOU", saida)
        self.assertIn("stat=FALHOU", saida)
        self.assertIn("limpo=ok", saida)
        self.assertIn("ok=ok", saida)

    def test_s61_guardian_does_not_lie_after_a_finished_netinit(self):
        """GT-S61: no HP o netinit TERMINOU em SEM-DRIVER mas o trap nao
        conseguiu tirar o lock (`rmdir: permission denied`): o guardiao
        escreveu `morreu sem trap` e `A-LIGAR? netinit ... morreu`.  Agora so'
        publica o A-LIGAR? quando o estado ainda e' o A-LIGAR do inicio."""
        source = SOURCE.read_text()
        guardiao = source.split("net_pid=$$")[1].split(")) >>\"$net_log\"")[0]
        self.assertIn('st=$(cat "$net_status" 2>/dev/null)', guardiao)
        self.assertIn("''|A-LIGAR)", guardiao)
        self.assertIn("terminou em '$st'; o trap nao tirou o lock", guardiao)

    def test_s61_try_driver_rejects_exit_zero_without_the_driver(self):
        """Comportamento (o caso do HP das 11:16): um `service` que imprime o
        `parse error` do configfile e sai com 0 NAO pode dar o driver como
        activo; um `service` que sai com 0 e escreve `anunciado` no rasto do
        driver pode."""
        source = SOURCE.read_text()
        base = source.split("# 1. driver")[0]

        def sandbox_text(run, conf, svc):
            texto = base.replace("/var/run/", str(run) + "/")
            texto = texto.replace("/etc/system.conf.d/", str(conf) + "/")
            texto = texto.replace("/tmp/girotron-", str(run) + "/girotron-")
            texto = texto.replace("/bin/service", str(svc))
            texto = texto.replace('"/service/$cand"', '"%s/bcm5762"'
                                  % str(run.parent))
            return texto

        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            run = root / "run"
            conf = root / "conf"
            run.mkdir()
            conf.mkdir()
            (run / "girotron-netcfg").write_text("")
            (conf / "bcm5762").write_text("service bcm5762 { };\n")
            (root / "bcm5762").write_text("#!/bin/sh\nexit 0\n")
            (root / "bcm5762").chmod(0o755)
            svc = root / "service"
            svc.write_text(
                '#!/bin/sh\n'
                'echo "\\"/usr/pkg/etc/system.conf.d/bcm5762\\", line 1: '
                'parse error at \'\'" >&2\n'
                'echo "  $*" >>"%s/chamadas"\n'
                'exit 0\n' % str(run))
            svc.chmod(0o755)
            script = sandbox_text(run, conf, svc)
            script += ('\npreparar_rasto bcm5762\ntry_driver bcm5762\n'
                       'echo "resultado=$?"\n')
            path = root / "netinit.sh"
            path.write_text(script)
            env = dict(os.environ)
            env.pop("GIROTRON_NET_TEST", None)
            env["GIROTRON_NET_REQUEST"] = "1"
            saida = subprocess.run(["sh", str(path)], cwd=str(root), env=env,
                                   capture_output=True, text=True,
                                   timeout=90).stdout
            chamadas = (run / "chamadas").read_text().count("\n")
            # o netinit faz `exec >>"$net_log" 2>&1`: o resultado esta' no log
            saida = (run / "girotron-net.log").read_text()
        self.assertIn("resultado=1", saida,
                      "o exit=0 com parse error nao pode dar o driver activo")
        self.assertIn("tentativa nao conta", saida)
        self.assertGreaterEqual(chamadas, 2, "devia repetir o `up`")
        # ... e o mesmo service com a marca `anunciado` no rasto e' aceite.
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            run = root / "run"
            conf = root / "conf"
            run.mkdir()
            conf.mkdir()
            (run / "girotron-netcfg").write_text("")
            (conf / "bcm5762").write_text("service bcm5762 { };\n")
            svc = root / "service"
            (root / "bcm5762").write_text("#!/bin/sh\nexit 0\n")
            (root / "bcm5762").chmod(0o755)
            svc.write_text(
                '#!/bin/sh\n'
                'printf "bcm5762: init: anunciado (drv.net.bcm5762_0)\\n" '
                '>>"%s/girotron-bcm5762.log"\n'
                'exit 0\n' % str(run))
            svc.chmod(0o755)
            script = sandbox_text(run, conf, svc)
            script += ('\npreparar_rasto bcm5762\ntry_driver bcm5762\n'
                       'echo "resultado=$?"\n')
            path = root / "netinit.sh"
            path.write_text(script)
            saida = subprocess.run(["sh", str(path)], cwd=str(root), env=env,
                                   capture_output=True, text=True,
                                   timeout=90).stdout
            saida = (run / "girotron-net.log").read_text()
        self.assertIn("resultado=0", saida)
        self.assertIn("anunciou-se", saida)


if __name__ == "__main__":
    unittest.main()