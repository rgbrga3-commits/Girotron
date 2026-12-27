
## S58 (2026-12-26) -- o rtl8169 recebia 0 dispositivos do PCI (`sem dispositivo`); ACL por classe + o PCI a varrer o bus que numera + ENXIO em vez de panic

Sonda do operador, 26-12 (duas metades: `x:/sonda.md` 10:24:10, logo depois de
`rede`, e `x:/sonda-1.md` 10:25:26, no fim):

```
rtl8169: probe: pci_first_dev sem dispositivo
rtl8169: DL_CONF -> ENXIO (re_seen=0)
e1000(196646): panic: sys_irqsetpolicy failed: -1
virtio_net(196654): panic: virtio-net: No device found
RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0) virtio_net=nao(dl=0)
```

e no `girotron-pci-init.log` (ultimos 2048 B) 4 buses varridos, 28
dispositivos (`record_irq_begin=27`, o ultimo em `bus=3`, IRQ 19 da ACPI),
`pci_intel_init=0`, `init_complete=0` -- **sem um unico `vid:did` e sem o ACL**
(era `probe_bus_slot` x 1024 linhas).

### O que se fez (GT-S58)

1. `service/pci` (`_tools/tmp-s58-pci-patch.py`): `pci_trace()` livre grava
   `dev <ind> <bus>.<dev>.<func> <vid>:<did> sub ... cls b/s/i`, `acl ...`,
   `first_dev ...`, `reserve ...`, `bridge_bus0`, `bridge_probe`,
   `complete_bridge`; sai o `probe_bus_slot`; o `complete_bridges()` passa a
   **habilitar a ponte** e a chamar `probe_bus(i)` + `do_pcibridge(i)` (o MINIX
   numerava o bus e nunca o varria).
2. `service/rtl8169` (`_tools/tmp-s58-rtl8169-patch.py`): `rl_probe()`
   percorre os visiveis, aceita `rl_aceita(vid,did)` (10ec:* menos 8139 + as
   marcas do ACL antigo), grava `probe: visivel devind=N vvvv:dddd`, trunca o
   rasto em cada arranque.
3. `service/e1000` + `service/virtio_net` (`_tools/tmp-s58-netdrv-patch.py`):
   sem placa respondem DL_CONF **ENXIO** (fim dos dois `panic`); guarda de
   vendor no e1000.
4. `etc/system.conf.d/rtl8169`: `pci class 2/0;` (Ethernet) -- o filtro da
   placa passa a ser o driver.
5. `etc/girotron-netinit`: `conta_sem_placa <cand>` (contagem **antes** do
   `service up`) -> com ENXIO o `hostaddr` e' morto em ~1 s; `rasto_pci()` no
   fim do log; `bounded 4` no `service down` do driver.

### Ensaios (QEMU do Windows, perfil do HP, NIC e1000)

`_tools/tmp-s58/` (`qwin-s58`, `qwin-s58b`, `qwin-s58c`):

- rasto PCI: `dev 2 0.2.0 8086:100e sub 1af4:1100 cls 02/00/00`,
  `acl entry=2 label=rtl8169_0 endpoint=163877 nrdev=10 nrcls=1`,
  `first_dev caller=163877 acl=1 nrdev=10 nrcls=1`, `first_dev result=1
  devind=2`;
- `rtl8169: probe: visivel devind=2 8086:100e` ->
  `probe: sem placa Realtek suportada (ver visiveis)` -> `DL_CONF -> ENXIO`
  (rejeitou o e1000 sem pendurar nada);
- `DL_CONF: o driver rtl8169 respondeu ENXIO (sem placa) em 1s` -> netinit
  **93 s -> 60/65 s**; `derrubar rtl8169: service down rtl8169_0 exit=0`;
- `ping gw rc=0`, `OK ao fim de 0 x 5 s` (8.8.8.8), estado final
  `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`; zero `panic`;
- topo (screendumps): USB=amarelo fixo, NET cinza -> amarelo -> **verde**
  (`_tools/tmp-s58/S58-rede-PCI-ACL.png`).

### Testes e entregavel

- `_tools/tests/test_girotron_s58_rede_pci.py` (9 OK); suite **281 testes, 2
  falhas** (as duas pre-existentes de `test_run_girotron_qemu_image`).
- Entregavel S58 sha256
  `91d1edce3af77904efbd08ed1a4d583a29e2f0d6e2d52579378a0f7ad63552e6`; S57 em
  `.img.s57-bak`; `scan64img.py` -> `OK: nenhum ELF 64 bits`.
- Diario completo: `_tools/S44-DIAGNOSTICO-REDE.md` sec. 24.

### Proximo passo no HP

Instalar a S58 e correr `rede`.  No fim do `girotron-net.log` (e no
`girotron-pci-init.log`) o `dev ... cls 02/00/00` traz o ID verdadeiro da placa
e o `acl ... nrcls=1` confirma o ACL por classe: com `10ec:xxxx` o rtl8169 tem
de fechar o `DL_CONF -> OK`; se o `cls 02/00/00` nao aparecer, a placa ficou
fora da tabela do PCI (ver `complete_bridge`/`bridge_bus0`); se aparecer com
outro vendor, nao ha driver no MINIX -- parar e falar com o operador.
