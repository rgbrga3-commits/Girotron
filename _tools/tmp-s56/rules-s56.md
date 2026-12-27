
## Rede no HP (S56, 2026-12-25) -- o rc.local nao pode prender o `/usr/etc/rc`; o rtl8169 tem rasto proprio
- **O `wait "$usb_startup_pid"` do rc.local tem de ficar LIMITADO** (60 s,
  `usb_wait`): o worker do boot-log USB procura um pendrive em 20 x 90 s e no
  HP nao ha pendrive -- com o `wait` sem tecto o `/usr/etc/rc` nunca sobe
  `random`, `pty`, `uds`, `ipc`, `log -dev /dev/klog` e `daemonize syslogd`, e
  sem `syslogd` nao ha `/var/log/messages` (`/var/log` -> `/usr/log`) e o
  netinit fica cego (sonda de 25-12 16:49: `mensagens dos drivers` vazio).
- **`etc/system.conf.d/rtl8169` tem de manter `ipc ... vfs` e `uid 0;`**: sem
  `vfs` o driver nao abre o ficheiro do rasto; sem `uid 0` corre com **uid 12**
  e o `open` de `/var/run` da' `EACCES` (13) -- medido no ensaio S56
  (`rasto: open /var/run/girotron-rtl8169.log falhou (errno=13 uid=12)`).
- **`/var/run/girotron-rtl8169.log`** (GT-S56 no driver, `rl_trace()`) e'
  o unico canal garantido para ver o rtl8169 no HP: `init: comecei`,
  `init: anunciado`, `DL_CONF recebido`, `probe: pci_first_dev ...`,
  `probe: bar0=.. bar1=.. irq=..`, `registos em I/O|MMIO`,
  `vm_map_phys falhou`, `reset: CR=..`, `reset: TCR=.. modelo=..`,
  `init_hw ok: mac=..`, `DL_CONF -> ENXIO|OK`.  O netinit mostra-o no fim do
  `girotron-net.log` (`rasto_driver`), que e' o que a sonda copia.
- **16 (EBUSY) do `service up /service/inet` NAO e' sucesso**: o inet le o
  `/etc/inet.conf` so' no arranque; com outro driver a correr, o DL_CONF do
  candidato novo nunca sai (era o `rtl8169=nao(dl=0)` com tudo `dl=0`).  O
  netinit derruba (`service down inet`, 3 s) e sobe outra vez.
- `repor_log` no netinit garante `/service/log` + `/usr/bin/syslogd` quando
  falta `/var/log/messages`; `mensagens_rede` diz explicitamente quando o
  ficheiro falta e aceita as maiusculas dos drivers (`RTL8169:`) e `inet:`.
- Ensaio: `_tools/tmp-s56-netdiag.py` + `_tools/tmp-s56/run-qemu.ps1` (QEMU
  Windows, perfil do HP, `-smp 1`, NIC e1000); serial em
  `_tools/tmp-s56/qwin-s56/ser.txt`.  Entregavel S56 `9341d28c...`
  (S54F em `.img.s55-bak`).
