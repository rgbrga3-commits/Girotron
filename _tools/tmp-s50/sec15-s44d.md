### 15.7 Em aberto

- **o EINVAL do VFS volta a aparecer?**  Nao se sabe por que e' que o
  `sys_datacopy_wrapper` falha no HP e nao no QEMU.  O netinit passou a
  sobreviver-lhe (3 tentativas, 2 voltas no mesmo candidato, sem esperar o
  tecto); um contador no VFS (`fetch_name`/`vm_vfs_procctl_handlemem`) diria
  se continua a acontecer, mas isso e' mexer no VFS -- fora do ambito.
- **`devmand` morto** (ponto 5 de 15.2): o mesmo EINVAL o derruba (o
  `/sys/events` nao abre).  Sem `devmand`, o teclado/rato USB ficam sem
  gestor.  Uma reposicao (`service up /service/devmand`) resolveria; nao foi
  feito (fora do ambito da rede).
- **o `denied request 53` por netinit** (1, 2 s, dentro do `hostaddr`):
  continua atribuido ao `inet` a reagir ao DL_CONF falhado; instrumentar o
  `inet` (`eth_restart`/`eth_check_driver`) e' o passo seguinte se incomodar.
- **HP**: gravar esta imagem e correr `rede`/`inet`; a sonda deve mostrar
  `inet ativo com rtl8169 (tentativa N)`, o `DL_CONF` a fechar (com as linhas
  do rtl8169: `bar0=... bar1=... irq=...`, `registos em I/O|MMIO`) e o estado
  `CONFIGURADO ...`; se o `inet` falhar as 3 tentativas, o log dira'
  `nao(inet=22)` -- e ja' nao culpa o driver.
