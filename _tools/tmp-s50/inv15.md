15. **S50 (2026-12-24): a sonda do HP com o S49 -- o `inet` que nao subia
    (`stat` -> EINVAL do VFS), o `bounded` sem status e os drivers de rede que
    ainda chamavam `exit()` no SIGTERM** -- `x:/sonda.md` (antes do `rede`) vs
    `x:/sonda-1.md` (46 s depois): `net` = `A-LIGAR driver virtio_net (4/4)`,
    `devmand` **fora do `procs`** (morreu 18:45:35), `vigia: loop_max=3066
    loop_lentas=6` (antes: 266 / 0) e 5 x `SYSTEM: denied request 53`.  O
    `girotron-net.log` (3451 B, a sonda mostra 1536) tem:
    `/service/inet: Invalid argument` / `/bin/service: couldn't get stat
    binary` / `/etc/girotron-netinit: cannot create /tmp/girotron-bounded.864:
    error 22` / `comando: /bin/service -c up /service/inet -dev /dev/ip tempo
    esgotado (8s)` -> `INET-FALHOU` -> `DRIVER-FALHOU driver=rtl8139 (DL_CONF
    nao fechou)`.  **Causa**: o `stat("/service/inet")` do proprio `service`
    (`commands/service/service.c:270`) recebe **EINVAL** do VFS --
    `servers/vfs/utility.c: fetch_name()` converte QUALQUER falha do
    `sys_datacopy_wrapper()` (copia do caminho do chamador para o VFS) em
    EINVAL (cadeia VFS -> VM `vm_vfs_procctl_handlemem` ->
    `servers/vm/pagefaults.c: handle_memory_step`: `map_lookup` NULL ->
    EFAULT, `map_pf` ENOMEM, `do_procctl` EINVAL); o mesmo EINVAL apanhou o
    subshell do `bounded` (o `echo $?` falhava a criar o ficheiro do status ->
    8 s de tecto e SIGKILL a um pid morto).  Como o `inet` nao subia, o
    `dl_conf_probe` NUNCA corria e o log culpava o driver.  **S50**: (a)
    `e1000.c` (`e1000_stop`), `rtl8139.c` (`exit(0)`) e `virtio_net.c`
    (`exit(1)`) deixam de chamar `exit()` no SIGTERM (igual ao `rtl8169` do
    S48) -- cada derrube era um `denied request 53` + `for(;;)` 2 s -> era o
    `loop_max=3066`; (b) `inet_apontar` sobe o `inet` **sem `-c`** (RSS_COPY:
    o RS lia 464 KB pelo VFS) e com **3 tentativas** de 1 s (0/16 = sucesso);
    (c) `bounded` sai com **125** quando o filho morre sem status (sem os 8 s
    nem o SIGKILL) e o 125 nao dispara a 2.a tentativa com `-c`; (d)
    `tentar_candidato` + `candidato_com_repeticao`: veredicto
    `nao(<passo>=<exit>)` com passo `up`|`inet`|`dl` e, se falhou o `inet`,
    repete o **mesmo** candidato uma vez.  `service/e1000` 62 300 B
    `b18d7743...`, `service/rtl8139` 68 348 B `b274512b...`,
    `service/virtio_net` 66 794 B `167af229...`, `etc/girotron-netinit`
    36 846 B `4324de91...`; imagem sha256
    `6d660e025827060b1f20aa7232e5f8eb1eb83a30a549594f79e192197fd6dd72`
    (backup `.img.s50-bak` = `8f59b0b2...` do S49), rebuild
    `_tools/tmp-s50-img.py`, `Verify-GiroTron-Final-Image.sh <img>` -> OK,
    **31 testes OK** (3 novos do S50).  Ensaio S50 no QEMU do Windows
    (`-smp 1`, e1000, `_tools/tmp-s50/qwin-s50/ser.txt`): `comando:
    /bin/service up /service/inet -dev /dev/ip exit=0` -> `inet ativo com
    rtl8169 (tentativa 1)` -> `DRIVER-FALHOU driver=rtl8169 (dl falhou,
    exit=0)` -> `RESUMO: rtl8169=nao(dl=0) e1000=OK` -> DHCP -> `CONFIGURADO
    driver=e1000 ip=10.0.2.15 internet=nao`.  Simulacao do EINVAL
    (`_tools/tmp-s50/gen-sim.py`): `INET-TENTATIVA 1/3` / `2/3` (exit=22) e
    `inet ativo com e1000 (tentativa 3)`.  Diario:
    `_tools/S44-DIAGNOSTICO-REDE.md` sec. 15.
