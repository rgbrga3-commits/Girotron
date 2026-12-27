
---

## S56 (2026-12-25) -- HP sem internet: o `rtl8169=nao(dl=0)` sem uma linha dos drivers; o rc.local prendia o `/usr/etc/rc`

- **Sonda do HP** (`x:/sonda.md`, 25-12 16:49, imagem S54F): `net` =
  `SEM-DRIVER`; `RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0)
  virtio_net=nao(dl=0)`; `mensagens dos drivers (via /var/log/messages)` VAZIO;
  e a lista de processos **sem `log` nem `syslogd`** (nem `random`, `pty`,
  `uds`, `ipc`, `printer`, `update`, `cron`).
- **Causa do silencio**: o `rc.local` (ramo `/etc/girotron-bootlog`) ficava no
  `wait "$usb_startup_pid"` (o worker procura um pendrive em 20 x 90 s) e o
  `/usr/etc/rc` -- que sobe `log -dev /dev/klog` e `daemonize syslogd` DEPOIS
  do rc.local -- nunca chegava la'.  Sem syslogd nao ha `/var/log/messages`
  (`/var/log` -> `/usr/log`): os quatro `dl=0` nao diziam nada.
- **S56** (`_tools/tmp-s56-img.py --final`, 4 ficheiros):
  1. `usr/etc/rc.local` (GT-S56): `wait` do worker do boot-log USB com
     **limite de 60 s** (o worker segue em segundo plano).
  2. `service/rtl8169` (GT-S56, `_tools/tmp-s56-rtl8169-patch.py`): rasto em
     **`/var/run/girotron-rtl8169.log`** (init, anuncio, DL_CONF, probe
     vid/did/BARs, I/O ou MMIO, reset CR/TCR/modelo, MAC, DL_CONF ENXIO/OK) +
     aviso `open ... falhou (errno=N uid=N)`.
  3. `etc/system.conf.d/rtl8169`: `ipc ... vfs` + **`uid 0;`** -- medido: sem
     uid o driver corre com **uid 12** e o `open` de /var/run da' EACCES(13).
  4. `etc/girotron-netinit` (GT-S56): `repor_log` (log+syslogd se faltar
     `/var/log/messages`), `mensagens_rede` (diz quando falta; maiusculas
     `RTL8169:`, `inet:`, `eth_`; 120 linhas), `rasto_driver` no fim do log,
     **16 (EBUSY) do inet derruba e sobe outra vez** (o inet so' le o
     `/etc/inet.conf` no arranque) e DL_CONF 15 s -> 20 s.
- **Ensaio S56** (QEMU Windows, perfil do HP, `-smp 1`, NIC e1000;
  `_tools/tmp-s56-netdiag.py` + `_tools/tmp-s56/run-qemu.ps1`; serial
  `_tools/tmp-s56/qwin-s56/ser.txt`): `procs` com `random/pty/uds/ipc/log/
  printer/update/cron/syslogd`; `log/syslogd presente`; rasto do rtl8169
  visivel (`init: comecei` ... `DL_CONF -> ENXIO`); `e1000` OK -> DHCP ->
  `CONFIGURADO ip=10.0.2.15` em 57 s.  Apareceu tambem
  `PM: coredump signal 6 for <pid> / girotron` ~90 s depois do desktop (filho
  da sonda de volumes) -- a confirmar no HP agora que ha `/var/log/messages`.
- **Entregavel S56**: sha256
  `9341d28c908c7e21c27402f701df6e816708ba420282cfd86f400ca3f1f32697`
  (S54F em `.img.s55-bak`, `75d63ed5...`).  Suite: **269 testes, 2 falhas**
  (as duas pre-existentes de `test_run_girotron_qemu_image`).
- **Proximo no HP**: `rede` e sonda; o fim do `girotron-net.log` traz o
  `rasto do driver rtl8169` com o ponto onde o 8168 para.
