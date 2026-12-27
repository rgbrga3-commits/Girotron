# Histórico de sessões

Linha do tempo das sessões de correcção. O diário detalhado (com hashes,
saídas de comandos e provas) está em
[`../_tools/S44-DIAGNOSTICO-REDE.md`](../_tools/S44-DIAGNOSTICO-REDE.md) para a
rede e em [`../CONTINUAR-PROJETO.md`](../CONTINUAR-PROJETO.md) para o resto.

## Antes da rede (resumo)

| Data | Marco |
|---|---|
| 2026-11 | Protótipo do desktop GiroTron (VBE, dock, HDC), linha R46/15b. |
| 2026-11-19 | Imagem final USB; base `girotron-15b-hid-proof-ohci-interrupt-idle-v1.img` (sha `5f1fe42d…`) declarada base canónica. |
| 2026-12-06 | PAE (v69) e AVX/XSAVE no kernel; `MINIXAI` (Mamba/SSM) e `SYS_AI`. |
| 2026-12-13 | Porte do llama2 (`girotron-15b-llama2.img`); modelo na FAT32 de 96 MiB. |
| 2026-12-14 | Entrega final **menu 1..7** + modelo (`girotron-15b-llama2-final-menu7-model.img`); base passa a `girotron-15b-eolita-noscan.img`. |
| 2026-12-17 | Sonda reformulada (só leitura de `/var/run`); `hdaudio` só depois de montar as partições; fim do «loop interno» que atrasava a interface. |
| 2026-12-18 | `/usr/bin/sonda` como binário independente; estados de som/rede/IA publicados. |
| 2026-12-20 | Rede **só a pedido**; senha de arranque no LBA 2 (SHA-256). |
| 2026-12-21 | `inet`/`rede` no console e no Shell; senha no monitor. |
| 2026-12-22 | `GET_CPUINFO` do `libsys` (o `e1000` morria com 215, o `rtl8169` não respondia ao `DL_CONF`) — sessões **S44**. |

## Sessões de rede (S44–S61)

| Sessão | Tema | Resultado |
|---|---|---|
| **S44** | `GET_CPUINFO`/ABI de `phys_bytes` (64 vs 32 bits), `libsys.a` antigo | `e1000` deixa de morrer; `rtl8169` responde ao `DL_CONF` no QEMU |
| **S45** | «A-LIGAR» eterno; escolha do driver sem prova; blindagem USB | Progresso visível no estado; lock obsoleto; ensaio no QEMU do Windows com `-smp 1` |
| **S46** | `SEM-IP` no HP: o `-label` do driver | `service up … -label` corrigido |
| **S47** | Sonda do HP: `SEM-DRIVER`, rtl8169 mudo, OFFER do DHCP não recebido no QEMU | Captura pcap; diagnóstico do caminho do `dhcpd` |
| **S48** | `exit()` dos drivers de rede que o kernel nega (`for(;;)` em `sef_exit`), `/var/log/messages`, BAR do 8168 | Drivers deixam de sair pelo caminho errado |
| **S49** | Ensaio passo-a-passo; `RCTL.BAM` do e1000 (o OFFER que o `dhcpd` nunca via) | DHCP a funcionar no QEMU |
| **S50** | Sonda do HP: `inet` não subia (`stat` → EINVAL do VFS), `bounded` sem status | `bounded` com ficheiro de status próprio |
| **S51** | `devmand` reposto no netinit; `inet` sem `sef_exit` no SIGTERM | `inet` sobe |
| **S52** | Tentativa (recusada): `system EXIT;` nos `.conf` da rede | Revertido |
| **S53** | O kernel a dizer quem faz o `denied request 53` | Medido: não era o `derrubar_driver` nem o `kill` do `hostaddr` |
| **S54F** | `SYSTEM: denied request 53` acaba: `service init` tinha `system NONE;` no `/etc/system.conf` | Corrigido |
| **S55** | Sequência que inicia a interface no HP; o filho da sonda de volumes do desktop era a lentidão | Sonda a pedido |
| **S56** | HP sem internet: `rtl8169=nao(dl=0)` sem uma linha dos drivers — o `rc.local` prendia o `/usr/etc/rc` (sem `log`/`syslogd`) | `rc` do `log`/`syslogd` corrigido |
| **S58** | O PCI não mostrava a placa do HP ao rtl8169; ACL por **classe** e servidor PCI a varrer o bus | `acl` por classe |
| **S59** | A placa do HP é uma **Broadcom BCM5762** → driver `bcm5762` novo (núcleo tg3 do iPXE) | `service/bcm5762`, `etc/system.conf.d/bcm5762` |
| **S60** | Sonda do HP com S59: `inet` não subiu (EINVAL do VFS) e o `sh` do netinit morreu com o lock na mão | Guardião do lock; 4 tentativas de `service up`; 6 de `inet` |
| **S61** | O `bcm5762` **nunca correu** no HP: o `service` saiu com 0 e o `bounded` leu um **directório** como status | `-config` (um `fopen`), `service_falou_no_log`, `driver_tem_rasto`, `diagnostico_vfs`, `bounded` com ficheiro regular |

## Onde está cada prova

* Cartões de prova (PNG): `_tools/tmp-s59/S59-bcm5762.png`,
  `_tools/tmp-s60/S60-rede-lock.png`, `_tools/tmp-s61/S61-driver-verificado.png`.
* Seriais dos ensaios: `_tools/tmp-s*/qwin-s*/…-serial.txt`.
* Sondas e logs do HP: [`LOGS/`](LOGS/).
* Suite de testes: `_tools/tests/` (318 testes; 2 falhas pré-existentes em
  `test_run_girotron_qemu_image`).
