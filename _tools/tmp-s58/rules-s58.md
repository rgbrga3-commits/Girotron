
- **O ACL `pci device` do PCI do MINIX e' um FILTRO**: o `visible()`
  (`drivers/bus/pci/pci.c`) so' deixa o `pci_first_dev`/`pci_next_dev` ver os
  dispositivos que casam com o `pci device VVVV:DDDD;` (ou `pci class`) do
  `/etc/system.conf.d/<driver>`.  No HP o rtl8169 recebia **0**
  (`probe: pci_first_dev sem dispositivo`) -> `DL_CONF -> ENXIO`.  Regra
  **GT-S58**: o `system.conf.d/rtl8169` tem `pci class 2/0;` (Ethernet, qualquer
  ID) **alem** dos 10 `pci device`, e quem filtra e' o driver
  (`rl_aceita`: `10ec:*` menos o 8139 + `1186:4300`, `1259:c107`, `1385:8169`,
  `16ec:0116`, `1737:1032`).  Um driver com ACL por classe **tem** de verificar
  o vendor (o e1000 tem `if (vid != 0x8086) return FALSE;`).
- **Ponte com Secondary Bus Number a 0**: `do_pcibridge` faz `continue` nesse
  caso e o `complete_bridges()` (MINIX) numerava o bus **sem nunca o varrer**.
  Regra **GT-S58**: em `complete_bridges()`, depois de escrever
  `PPB_PRIMBN/SECBN/SUBORDBN`, habilitar a ponte
  (`PCI_CR_IO_EN|MEM_EN|MAST_EN`) e chamar `probe_bus(i)` + `do_pcibridge(i)`.
- **Driver de rede sem placa responde ENXIO, nunca `panic`**: o HP nao tem
  placa Intel nem virtio; o `e1000` morria em `sys_irqsetpolicy failed: -1`
  (chamava o `e1000_init_hw` com `e->irq=0` sem `E1000_DETECTED`) e o
  `virtio_net` em `panic: No device found`.  O `inet` fica em limbo quando o
  `DL_CONF_REPLY` traz ENXIO (`net/inet/generic/eth.c`: NWIOGETHSTAT suspenso)
  -- por isso o `hostaddr` fica pendurado e o netinit tem de desistir pelo
  rasto (`conta_sem_placa`), nao pelo tecto de 20 s.
- **`conta_sem_placa <cand>`**: a contagem das marcas de "sem placa" e' **por
  candidato** e tirada **antes do `service up`** (em `tentar_candidato`): o
  DL_CONF pode chegar ainda durante o `inet_apontar`, antes de o
  `dl_conf_probe` arrancar -- foi o que o ensaio `qwin-s58` mostrou (o rasto
  do rtl8169 ja' tinha `DL_CONF -> ENXIO` antes da contagem).  O rasto do
  rtl8169 e' **truncado** no arranque de cada instancia (`unlink`).
- **Rasto do PCI na sonda**: o `girotron-pci-init.log` e' mostrado so' nos
  ultimos 2048 B -- nao pode ter ruido por slot (`probe_bus_slot` x 1024 sai).
  O `rasto_pci()` do netinit leva para o fim do `girotron-net.log` as linhas
  `cls 02/` (placas de rede), `cls 06/04` (pontes), `acl`, `first_dev`,
  `reserve`, `complete_bridge` e o total de `dev`.
- **`service down <driver>_0` com tecto de 4 s** (`bounded 4`; era 2 e deu
  124 no `qwin-s58b`, logo depois do `down inet`).
- Ensaio: `_tools/tmp-s58/run-qemu.ps1` (perfil do HP, NIC e1000) + imagem
  `_tools/tmp-s58-netdiag.py`; screendumps `_tools/tmp-s58/shotloop.py` +
  `_tools/tmp-s57/topo.py` + `montage.py`.  Entregavel S58 `91d1edce...`
  (S57 em `.img.s57-bak`); diario `_tools/S44-DIAGNOSTICO-REDE.md` sec. 24.
