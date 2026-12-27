---

## S50 (2026-12-24) -- a sonda do HP com o S49: o `inet` que nao subia
## (`stat` -> EINVAL do VFS), o `bounded` sem status e os drivers que ainda
## chamavam `exit()` no SIGTERM

**As duas sondas** (`x:/sonda.md` 18:44:53 antes do `rede`, `x:/sonda-1.md`
18:46:41): depois do `rede` o `net` fica `A-LIGAR driver virtio_net (4/4)`,
o `devmand` **desaparece do `procs`** (morreu 18:45:35, o mesmo EINVAL a
impedir-lhe o `open("/sys/events")` e o `sh` a `stat(".")`), o `vigia` passa
de `loop_max=266 loop_lentas=0` para `loop_max=3066 loop_lentas=6` e o
`/var/log/messages` ganha 5 `SYSTEM: denied request 53`.

**A causa do `inet`**: no `girotron-net.log` (o inteiro tem 3451 B, a sonda
mostra 1536) esta':
`/service/inet: Invalid argument` -> `/bin/service: couldn't get stat
binary` -> `/etc/girotron-netinit: cannot create /tmp/girotron-bounded.864:
error 22` -> `comando: /bin/service -c up /service/inet -dev /dev/ip tempo
esgotado (8s)` -> `INET-FALHOU` -> `DRIVER-FALHOU driver=rtl8139 (DL_CONF
nao fechou)`.  E' o `stat("/service/inet")` do proprio `service`
(`commands/service/service.c:270`) a receber **EINVAL** do VFS:
`servers/vfs/utility.c: fetch_name()` converte qualquer falha do
`sys_datacopy_wrapper()` (copia do caminho do chamador para o VFS) em EINVAL
(cadeia: VFS -> VM `vm_vfs_procctl_handlemem` ->
`servers/vm/pagefaults.c: handle_memory_step`).  O mesmo EINVAL apanhou o
subshell do `bounded` (nao criou o ficheiro do status -> 8 s de tecto e
SIGKILL a um pid ja' morto).  Como o `inet` nao subia, o `dl_conf_probe`
nunca corria e o log culpava o driver.

**S50 (so' o que muda)**:

1. **drivers** (`_tools/tmp-s50-drivers-patch.py`, GT-S50, WSL non-PAE):
   `e1000.c` (`e1000_stop`), `rtl8139.c` e `virtio_net.c` deixam de chamar
   `exit()` no SIGTERM (igual ao `rtl8169` do S48) -- cada derrube era um
   `denied request 53` + `for(;;)` 2 s na prioridade do driver, que e' o
   `loop_max=3066` da sonda-1.  `service/e1000` 62 300 B sha `b18d7743...`
   (o BAM do S49 mantem-se), `service/rtl8139` 68 348 B sha `b274512b...`,
   `service/virtio_net` 66 794 B sha `167af229...`;
2. **netinit** (`_tools/tmp-s50-netinit-patch.py`; `etc/girotron-netinit`
   36 846 B sha `4324de91...`):
   - `inet_apontar`: `bounded 8 /bin/service up /service/inet -dev /dev/ip`
     **sem `-c`** (RSS_COPY: o RS lia os 464 KB do inet pelo VFS) e ate' **3
     tentativas** de 1 s (`INET-TENTATIVA n/3 falhou (exit=N)`), 0/16 =
     sucesso, `inet ativo com <drv> (tentativa N)`;
   - `bounded`: `kill -0` no filho -> sai com **125** (`terminou sem status
     (VFS EINVAL?); sem esperar o tecto`) em vez de esperar os `limit` s; o
     125 nao dispara a 2.a tentativa com `-c`;
   - `tentar_candidato` + `candidato_com_repeticao`: veredicto
     **`nao(<passo>=<exit>)`** (`up`/`inet`/`dl`) e, se falhou o `inet`,
     repete o **mesmo** candidato uma vez.

**Entregavel S50**: imagem sha256
`6d660e025827060b1f20aa7232e5f8eb1eb83a30a549594f79e192197fd6dd72`
(396 361 728 B; backup `.img.s50-bak` = `8f59b0b2...` do S49), rebuild
`_tools/tmp-s50-img.py`, `Verify-GiroTron-Final-Image.sh <img>` = OK,
**31 testes OK** no WSL (3 novos do S50 em `test_girotron_netinit.py`).

**Ensaio S50 (QEMU do Windows, `-smp 1`, NIC e1000, `_tools/tmp-s50/run-qemu.ps1`,
serial em `_tools/tmp-s50/qwin-s50/ser.txt`)**: `comando: /bin/service up
/service/inet -dev /dev/ip exit=0` -> `inet ativo com rtl8169 (tentativa 1)`
-> `DRIVER-FALHOU driver=rtl8169 (dl falhou, exit=0)` -> `RESUMO:
rtl8169=nao(dl=0) e1000=OK` -> OFFER/ACK -> `Address set to 10.0.2.15/24` ->
`estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao`.  O `denied
request 53` que sobra (1 por netinit, dentro da janela do `hostaddr`)
mantem-se: e' o `inet` a reagir ao DL_CONF falhado, nao os drivers.

**Simulacao do EINVAL do HP** (`_tools/tmp-s50/gen-sim.py`, `sim.sh`): o
`inet_apontar` real contra um `service` falso que falha com exit=22 nas duas
primeiras chamadas ->
`INET-TENTATIVA 1/3 falhou (exit=22) com e1000` / `2/3` /
`inet ativo com e1000 (tentativa 3)` e `RESULT=0`.

**Proximo passo (operador)**: gravar esta imagem e correr `rede`/`inet` no
HP.  A sonda deve mostrar `inet ativo com rtl8169 (tentativa N)`, o `DL_CONF`
a fechar (linhas do rtl8169: `bar0=... bar1=... irq=...`, `registos em
I/O|MMIO`) e `CONFIGURADO ...`; se o `inet` falhar as 3 tentativas o log dira'
`nao(inet=22)` e **ja' nao culpa o driver**.  Diario completo:
`_tools/S44-DIAGNOSTICO-REDE.md` sec. 15.
