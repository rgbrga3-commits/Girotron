# Rede e internet do GiroTron

A rede é ligada **a pedido**, por um script de shell que corre **depois** do
desktop: `/etc/girotron-netinit` (fonte:
`minix/releasetools/girotron-netinit.sh`, 64 439 B, sha256
`aee6fd4b…`). O diário completo das sessões de rede (S44–S61) está em
[`../_tools/S44-DIAGNOSTICO-REDE.md`](../_tools/S44-DIAGNOSTICO-REDE.md).

## Porque não no `rc.local`

Em arranque o servidor de recursos (RS) está saturado pelos workers do
USB/HDC: o `service up /service/e1000` ficava preso e o `run_with_timeout`
acabava por matar o que não devia. Depois do desktop o sistema está calmo e o
mesmo comando responde em menos de um segundo.

## Política: só a pedido

O `netinit` recusa qualquer activação que não traga uma das marcas:

| Marca | Quem a define |
|---|---|
| `GIROTRON_NET_REQUEST=1` | `net_activate()` no desktop: comando `inet`/`rede` no console **ou no Shell**, botão **INET** do modal de drivers, botão **APLICAR** do modal de internet |
| `GIROTRON_NET_TEST=1` | ensaios automáticos (bloco `girotron_net_auto` do `rc.local`) |

Sem marca: `DESATIVADA (a pedido: inet/rede no console)` em
`/var/run/girotron-net.status` e saída 0.

## O que o script faz

1. **Tranca**: `mkdir /var/run/girotron-net.lock` (atómico); grava o PID em
   `/var/run/girotron-net.pid`; tranca obsoleta (PID que já não existe) é
   removida; um **guardião** em filho vigia o PID a cada 2 s e, se o netinit
   morrer sem trap, tira o lock e publica `A-LIGAR? netinit (pid N) morreu`.
2. **Escolhe o driver**: percorre os candidatos por ordem —
   `rtl8169`, `bcm5762`, `rtl8139`, `e1000`, `virtio_net` — e para cada um:
   * trunca o rasto `/var/run/girotron-<driver>.log` (como root, `chmod 666`)
     para que a verificação seja desta tentativa;
   * `service up /service/<driver> -config /etc/system.conf.d/<driver>`
     (**um só `fopen`**; ver «O EINVAL do VFS» abaixo);
   * **verifica duas coisas**: (a) a saída do `service` não pode conter
     `parse error`, `Invalid argument`, `no passwd`, `not found in`,
     `couldn't get stat` ou `is a directory` (`service_falou_no_log`);
     (b) o rasto do driver tem de conter `anunciado` (`driver_tem_rasto`);
   * se as duas passarem, o driver conta como activo; senão tenta o seguinte.
3. **`inet`**: escreve `/etc/inet.conf` com o driver escolhido, arranca o
   `inet` e aponta o `hostaddr` (DL_CONF) ao driver — com retentativas e a
   mesma verificação de saída do `service`.
4. **Endereço**: DHCP (por omissão) ou estático, conforme
   `/var/run/girotron-netcfg`:
   `MODO=dhcp|estatico`, `IP=`, `MASCARA=`, `GATEWAY=`.
5. **Publica o estado** em `/var/run/girotron-net.status` e o diário em
   `/var/run/girotron-net.log`, com eco no `/dev/tty00`.
6. **`ai_netd`** (Master/Slave TCP 8080) só sobe quando há rede.

## Estados publicados

| Estado | Significado |
|---|---|
| `A-LIGAR <passo>` | a ligar (amarelo no ícone NET) |
| `CONFIGURADO driver=<d> ip=<ip> internet=<sim\|nao>` | pronto (verde) |
| `SEM-DRIVER (ver /var/run/girotron-net-pci.log)` | nenhum dos 5 candidatos arrancou |
| `SEM-IP` | driver activo mas sem endereço |
| `DESATIVADA …` | pedido recusado (política) |

O ícone NET no desktop: **cinza** = desligada, **amarelo** = a ligar,
**verde** = pronta, **vermelho** = falhou.

## Candidatos e rastos

| Driver | Placa | Rasto |
|---|---|---|
| `rtl8169` | Realtek 8168/8111 (PCI) | `/var/run/girotron-rtl8169.log` |
| `bcm5762` | **Broadcom BCM5762 `14e4:1687`** (HP EliteDesk 705 G1) | `/var/run/girotron-bcm5762.log` |
| `rtl8139` | Realtek 8139 | `/var/run/girotron-rtl8139.log` |
| `e1000` | Intel 8254x (o NIC do QEMU) | `/var/run/girotron-e1000.log` |
| `virtio_net` | virtio-net (QEMU) | `/var/run/girotron-virtio_net.log` |

O rasto do PCI (ACL dos drivers, `acl entry=N label=<driver>_0`) fica em
`/var/run/girotron-net-pci.log`.

## O EINVAL do VFS — a causa de falhas «sem culpa do driver»

A sonda do HP de 27-12-2026 (imagem S60) mostrou:

```
up bcm5762: /bin/service up /service/bcm5762 -label bcm5762_0 ...
driver bcm5762: exit=0
service(bcm5762) disse:
  "/usr/pkg/etc/system.conf.d/bcm5762", line 1: parse error at ''
  cannot create /tmp/girotron-bounded.902: is a directory
```

* O `service` procura a configuração em
  `/usr/pkg/etc/system.conf.d/<label>` (directório que **não existe** nesta
  RAM-root), depois `/etc/system.conf.d/<label>` e por fim
  `/etc/system.conf`. O `fopen` do primeiro caminho apanhava o **EINVAL** do
  VFS e o `config_read` do libc (`lib/libc/gen/configfile.c`) imprime
  `"<ficheiro>", line 1: <strerror>` e sai com **1** — mas o `bounded` leu o
  código de saída errado (o ficheiro de status era um **directório**,
  `/tmp/girotron-bounded.902`, e `[ -s ]` + `cat` davam «sucesso»).
* Resultado: o netinit dizia `driver=bcm5762 anunciou-se (exit=0)` com o rasto
  do driver **vazio** e sem `acl entry=2 label=bcm5762_0` no PCI: o driver
  **nunca correu** e o `inet` ficou pendurado no `NWIOGETHSTAT`.
* No fim da mesma sessão o `/dev/null` era um **directório**, o `rmdir` do trap
  dava `permission denied` e o guardião dizia «morreu sem trap».

Correcções (GT-S61, só no `girotron-netinit`):

* `bounded` com status **por chamada** (`/tmp/girotron-bounded.$$.$seq`) e só
  ficheiro **regular** (`[ -f ] && [ -s ]`);
* `service_falou_no_log` e `driver_tem_rasto` (ver acima);
* `service up … -config /etc/system.conf.d/<driver>` (um `fopen` só);
* `diagnostico_vfs` no estado `SEM-DRIVER`: verifica `/dev/null` (dispositivo
  de caracteres vs **directório**), `/tmp`, `/var/run` e as linhas VM/VFS.

> Conclusão prática: **`exit=0` do `service` não é prova de que o driver
> arrancou**. A prova é o rasto do driver com `anunciado` + a linha
> `acl entry=N label=<driver>_0` no rasto do PCI.

## Ensaio de referência no QEMU (S61, perfil do HP, NIC `e1000`)

```
rede: a ligar (pedido explicito) - log em /var/run/girotron-net.log
rede: driver rtl8169 (1/5)
rede: driver rtl8169 activo
rede: DL_CONF nao fechou (driver sem placa)
rede: driver bcm5762 (2/5)
rede: driver bcm5762 activo
rede: DL_CONF nao fechou (driver sem placa)
rede: driver e1000 (3/5)
rede: driver e1000 activo
rede: dhcp
rede: ip=10.0.2.15 driver=e1000; a verificar a internet
rede: CONFIGURADO ip=10.0.2.15 internet=nao
rede: CONFIGURADO ip=10.0.2.15 internet=internet (tardia)
```

Evidência: `_tools/tmp-s61/qwin-s61/s61-serial.txt`; cartão de prova
`_tools/tmp-s61/S61-driver-verificado.png`.

## No HP EliteDesk 705 G1

O QEMU **não** emula a Broadcom BCM5762: o `bcm5762` responde sempre `ENXIO`
no QEMU (`probe: visivel devind=2 8086:100e` é o e1000 do QEMU). No HP real a
placa é `14e4:1687` e o esperado é:

```
probe: visivel devind=27 14e4:1687
```

seguido de `invariants`, PHY `0x85803780`, MAC e `link`, e então
`acl entry=2 label=bcm5762_0` no rasto do PCI e o `hostaddr` a fechar o
`DL_CONF`.

Logs reais do HP (2026-12-27, imagem S60):
[`LOGS/girotron-net-hp-2026-12-27.log`](LOGS/girotron-net-hp-2026-12-27.log) e
[`LOGS/sonda-hp-2026-12-27.md`](LOGS/sonda-hp-2026-12-27.md).

