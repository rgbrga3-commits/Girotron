24. **S58 (2026-12-26) -- o PCI nao mostrava a placa do HP ao rtl8169; ACL por CLASSE; o PCI varre o bus que numera**
    - **Sondas do HP** (`x:/sonda.md` 10:24:10 e `x:/sonda-1.md` 10:25:26,
      imagem S57):
      - `rtl8169: probe: pci_first_dev sem dispositivo` +
        `DL_CONF -> ENXIO (re_seen=0)` -- o driver recebeu **0** dispositivos
        do servidor PCI;
      - `e1000(196646): panic: sys_irqsetpolicy failed: -1` (sem placa
        detectada o `e1000_init_hw` era chamado com `e->irq=0` -> EPERM ->
        panic);
      - `virtio_net(196654): panic: virtio-net: No device found`;
      - `hostaddr` pendurado **20 s** em cada candidato (o inet fica em limbo
        com `DL_CONF_REPLY` = ENXIO);
      - `girotron-pci-init.log` (ultimos 2048 B): 4 buses varridos
        (`probe_bus_entered=0..3`), 28 dispositivos (`record_irq_begin=27`, o
        ultimo em `bus=3`, IRQ 19 pela ACPI), `pci_intel_init=0`,
        `init_complete=0` -- **sem um `vid:did` e sem o ACL** (o ficheiro era
        `probe_bus_slot` x 1024 linhas).
    - **Causa**: o `visible()` do PCI (ACL `pci device` de 10 IDs fixos no
      `system.conf.d/rtl8169`) nao aceitou a placa do HP, **ou** o dispositivo
      ficava fora da tabela `pcidev[]` -- o `do_pcibridge` faz `continue`
      quando o Secondary Bus Number vem a 0 e o `complete_bridges()` numerava o
      bus **sem o varrer**.
    - Correccoes **GT-S58** (4 binarios + 1 conf + netinit):
      - `service/pci` (`_tools/tmp-s58-pci-patch.py`): `pci_trace()` livre
        (`dev`/`acl`/`first_dev`/`reserve`/`bridge_*`/`complete_bridge`), sai o
        `probe_bus_slot`; `complete_bridges()` habilita a ponte
        (`PCI_CR_IO_EN|MEM_EN|MAST_EN`) e chama `probe_bus(i)` +
        `do_pcibridge(i)`;
      - `service/rtl8169` (`_tools/tmp-s58-rtl8169-patch.py`): `rl_probe()`
        percorre **todos** os visiveis, aceita `rl_aceita(vid,did)` = `10ec:*`
        (menos 8139) + as marcas do ACL antigo, grava
        `probe: visivel devind=N vvvv:dddd`, trunca o rasto no arranque
        (`unlink`);
      - `service/e1000` + `service/virtio_net`
        (`_tools/tmp-s58-netdrv-patch.py`): sem placa respondem DL_CONF
        **ENXIO** em vez de `panic`; guarda de vendor no e1000 (`0x8086`);
      - `etc/system.conf.d/rtl8169`: `pci class 2/0;` **alem** dos 10
        `pci device` (o filtro passa a ser o driver);
      - `etc/girotron-netinit`: `conta_sem_placa <candidato>` (contagem por
        candidato tirada **antes** do `service up`, em `tentar_candidato`) ->
        com ENXIO sai-se do `hostaddr` em ~1 s; `rasto_pci()` no fim do
        `girotron-net.log` (`cls 02/`, `cls 06/04`, `acl`, `first_dev`);
        `bounded 4` no `service down` do driver (dava 124).
    - Ensaio QEMU do Windows (perfil do HP, NIC e1000), `_tools/tmp-s58/`:
      - `qwin-s58`: rasto novo OK (`dev 2 0.2.0 8086:100e ... cls 02/00/00`,
        `acl entry=2 label=rtl8169_0 ... nrdev=10 nrcls=1`,
        `first_dev result=1 devind=2`), rtl8169 ve o e1000 e rejeita-o,
        e1000 validado, DHCP `10.0.2.15`, 8.8.8.8 OK, `internet=internet`;
        mas o netinit ainda esperou os 20 s (o ENXIO ja' estava no rasto
        antes da contagem);
      - `qwin-s58b`: `DL_CONF: o driver rtl8169 respondeu ENXIO (sem placa)
        em 1s` -> netinit **93 s -> 60 s**; `down rtl8169_0 exit=124`;
      - `qwin-s58c` (imagem final): `... ENXIO ... em 1s`,
        `derrubar rtl8169: service down rtl8169_0 exit=0`, netinit 65 s,
        `ping gw rc=0`, `OK ao fim de 0 x 5 s`, estado
        `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`; topo:
        `s58-00` USB=amarelo NET=cinza, `s58-02` USB=amarelo NET=amarelo,
        `acordado` USB=amarelo **NET=verde**; montagem
        `_tools/tmp-s58/S58-rede-PCI-ACL.png`.
    - Testes: `_tools/tests/test_girotron_s58_rede_pci.py` (**9 OK**);
      `test_girotron_netinit.test_driver_needs_dl_conf_proof` passou a
      `dl_conf_probe "$1"`.  Suite: **281 testes, 2 falhas** (as duas
      pre-existentes de `test_run_girotron_qemu_image`).
    - **Linhagem**: `scan64img.py` na entregavel -> `OK: nenhum ELF 64 bits`.
      Binarios: `service/pci` 250 916 B `86857e9e...`, `service/rtl8169`
      72 713 B `fafc23c9...`, `service/e1000` 62 396 B `32d28bb7...`,
      `service/virtio_net` 66 826 B `5c3d3609...`, `etc/girotron-netinit`
      `075db20a...`.
    - **Entregavel S58**: sha256
      `91d1edce3af77904efbd08ed1a4d583a29e2f0d6e2d52579378a0f7ad63552e6`
      (S57 em `.img.s57-bak`, `2130278c...`); rebuild
      `sh _tools/tmp-s58-build.sh` + `_tools/tmp-s58-img.py --final`.
      Diario: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 24.
