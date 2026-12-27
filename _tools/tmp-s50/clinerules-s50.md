## Rede: o `stat` do `service` pode dar EINVAL (VFS) -- o `inet` sobe 3x e sem `-c` (REGRA, 2026-12-24, S50)
- **Sintoma no HP** (`x:/sonda-1.md`, 46 s depois do `rede`):
  `/service/inet: Invalid argument` + `/bin/service: couldn't get stat
  binary` + `/etc/girotron-netinit: cannot create /tmp/girotron-bounded.<pid>:
  error 22` + `comando: /bin/service -c up /service/inet -dev /dev/ip tempo
  esgotado (8s)` -> `INET-FALHOU` -> `DRIVER-FALHOU ... (DL_CONF nao
  fechou)`.  O `dl_conf_probe` **nao chegou a correr**: o `inet` e' que nao
  subiu.
- **Porque**: o `stat("/service/inet")` do proprio `service`
  (`commands/service/service.c:270`) recebe **EINVAL** do VFS.
  `servers/vfs/utility.c: fetch_name()` converte **qualquer** falha do
  `sys_datacopy_wrapper()` (copiar o caminho do chamador para o VFS) em
  `err_code = EINVAL`; o wrapper falha quando a 1.a copia da' EFAULT e o
  pedido ao VM (`vm_vfs_procctl_handlemem` -> `servers/vm/pagefaults.c:
  handle_memory_step`) nao a resolve.  **E' o sistema, nao o driver**: o
  mesmo EINVAL apanha o subshell do `bounded` (`echo $? > ficheiro`), o
  `__getcwd` do `sh` (`stat(".")`) e o `open("/sys/events")` do `devmand`
  (que morre e deixa o teclado/rato USB sem gestor).
- **Regra do netinit** (nao repetir o erro): `inet` **sem `-c`** (RSS_COPY
  le os 464 KB do inet pelo VFS; o `/etc/usr/rc` do MINIX tambem nao usa
  `-c`) e com **3 tentativas** (o EINVAL e' transitorio; a tentativa que
  falha no `stat` nao lanca nada).  `16` (EBUSY) = o servico ja' corre =
  sucesso.  No log: `INET-TENTATIVA n/3 falhou (exit=N)` e
  `inet ativo com <drv> (tentativa N)`.
- **`bounded` nunca pode esperar o tecto por um filho morto**: `kill -0` no
  laco; filho morto sem status = **125** (`terminou sem status (VFS
  EINVAL?); sem esperar o tecto`), e o 125 **nao** dispara a 2.a tentativa
  com `-c`.  (No HP perdia 8 s por candidato e mandava SIGKILL a um pid que
  ja' nao existia.)
- **Veredicto por candidato**: `nao(<passo>=<exit>)` com passo `up`, `inet`
  ou `dl` (`tentar_candidato`); se o passo que falhou foi o `inet`, repete
  o **mesmo** candidato uma vez (`candidato_com_repeticao`) em vez de o
  descartar.
- **Todos os drivers de rede** (`rtl8169`, `e1000`, `rtl8139`,
  `virtio_net`) tem o SIGTERM **sem `exit()`**: o `exit()` de um servico
  SEF e' negado (`SYSTEM: denied request 53` = `SYS_EXIT`) e o `sef_exit()`
  fica em `for(;;) {}` ~2 s na prioridade do driver (o `loop_max_ms=3066`,
  `loop_lentas=6` da sonda-1).  Falta corrigir um?  Fazer o mesmo
  (`_tools/tmp-s50-drivers-patch.py`).
- Ver `_tools/S44-DIAGNOSTICO-REDE.md` sec. 15.
