---

## S51 (2026-12-25) -- `devmand` reposto pelo netinit + `inet` sem `sef_exit`
## no SIGTERM (os dois pontos abertos do S50)

**O que se fez** (opcao A escolhida pelo operador):

1. **`devmand`**: NAO e' um `service` -- e' o `rc.local:1254` que lanca
   `/bin/sh /etc/girotron-devmand-run &` (supervisor que faz `wait`, escreve
   `/var/run/girotron-devmand.status` e sai).  No HP morreu as 18:45:35 com
   `could not open event file /sys/events` e ninguem o repunha.  O netinit
   ganhou `repor_devmand()` (`_tools/tmp-s51-netinit-patch.py`, GT-S51):
   `devmand vivo (pid=N)` / `devmand morto ... a repor (1 tentativa)` /
   `devmand reposto (pid=N)` / `devmand NAO reposto` / `reposicao adiada`
   (se `/sys/events` ilegivel, nao tenta).
2. **`inet`**: e' SEF e nao instalava handler de sinal -- o SIGTERM do
   `service down inet` caia em `sef_exit(1)` -> `sys_exit` negado -> 53 +
   `for(;;)`.  Agora `sef_setcb_signal_handler(inet_cb_signal_handler)` so'
   registra e volta (`_tools/tmp-s51-inet-patch.py`; rebuild no WSL em
   `net/inet`; objdir `/root/obj.i386-nonpae/minix/net/inet/inet`).

**Entregavel**: `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
sha256 `24497565a9c4776d2a397e652ce952bb0507dbbf1eb711f1a1077fc869a2a4e8`
(396 361 728 B; backup `.img.s51-bak` = `6d660e02...` do S50), rebuild
`_tools/tmp-s51-img.py`; `etc/girotron-netinit` 38 992 B `611142f5...`;
`service/inet` 463 804 B `7ddca08b...`.  `Verify-GiroTron-Final-Image.sh` =
OK, **123 testes OK** no WSL (4 novos do S51), laboratorio
`_tools/tmp-s51/qwin-s51/ser.txt` (`devmand vivo (pid=62)` + DHCP +
`CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao`), desktop em
`_tools/tmp-s51/qwin-boot/shot.png`.

**S52 (tentado e RECUSADO)**: dar `system EXIT;` aos `.conf` da rede e pôr
na imagem o `/bin/service` reconstruido (o da imagem nao conhecia o nome:
`ignoring unknown call 'EXIT'`).  O ensaio
(`_tools/tmp-s52/qwin-s52b/ser.txt`) mostrou os avisos desaparecidos e o
**`denied request 53` ainda la'** (`from 163890`) -> a mascara destes cinco
servicos nao era a causa.  A entregavel foi **revertida para S51**.

**Fica em aberto (1 ponto)**: 1 `denied request 53` por `rede`, sempre dentro
do `derrubar_driver()` do candidato que falha (o rtl8169 no laboratorio; no HP
o mesmo caminho).  Candidatos ja' excluidos: `exit()` dos drivers (S48/S50),
SIGTERM do inet (S51), mascara EXIT (S52).  Para o apanhar: ler
`/proc/<pid>/psinfo` (procfs imprime `p_endpoint`, `fs/procfs/pid.c:99`)
enquanto o `rede` corre, ou -- mais simples -- uma linha no kernel
(`kernel/system.c:112`) a imprimir tambem `caller->p_name`.
