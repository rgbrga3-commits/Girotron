22. **S56 (2026-12-25) -- HP sem internet: `rtl8169=nao(dl=0)` e as
    "mensagens dos drivers" VAZIAS; o rc.local prendia o `/usr/etc/rc`
    (sem `log`/`syslogd`/`ipc`/`pty`/`uds`/`random`)**
    - Sonda do HP (`x:/sonda.md`, 25-12 16:49, imagem S54F): `net` =
      `SEM-DRIVER`, `RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0)
      rtl8139=nao(dl=0) virtio_net=nao(dl=0)`, `mensagens dos drivers (via
      /var/log/messages):` **vazio**, e na lista de processos **nao ha `log`
      nem `syslogd`** (nem `random`, `pty`, `uds`, `ipc`, `printer`, `update`,
      `cron`).
    - Causa do silencio: o `rc.local` (ramo `/etc/girotron-bootlog`) ficava no
      `wait "$usb_startup_pid"` -- o worker do boot-log procura um pendrive em
      20 x 90 s -- e o `/usr/etc/rc` so' sobe `random`/`pty`/`uds`/`ipc`/
      `log -dev /dev/klog`/`syslogd` DEPOIS do rc.local voltar.  Sem `syslogd`
      nao ha `/var/log/messages` (`/var/log` -> `/usr/log`) e o netinit fica
      cego.
    - Correccoes (4 ficheiros na imagem, `_tools/tmp-s56-img.py --final`):
      1. `usr/etc/rc.local` (GT-S56): espera **limitada a 60 s**
         (`usb_wait`, `kill -0`); o worker segue em segundo plano e o
         `/usr/etc/rc` continua.
      2. `service/rtl8169` (GT-S56, `_tools/tmp-s56-rtl8169-patch.py`):
         rasto do driver em **`/var/run/girotron-rtl8169.log`** (`rl_trace()`):
         `init: comecei`/`buffers prontos`/`anunciado`, `DL_CONF recebido`,
         `probe: pci_first_dev sem dispositivo` |
         `probe: devind=N 10ec:8168` | `probe: bar0=.. bar1=.. irq=..` |
         `registos em I/O|MMIO` | `vm_map_phys falhou` | `sem BAR utilizavel`,
         `reset: CR=..`, `reset: TCR=.. modelo=..`, `init_hw ok: mac=..`,
         `DL_CONF -> ENXIO|OK`; aviso `open ... falhou (errno=N uid=N)`.
      3. `etc/system.conf.d/rtl8169`: `ipc ... vfs` + **`uid 0;`** (1.o ensaio:
         sem uid o driver corre com uid 12 e o `open` da'
         `EACCES (13)`).
      4. `etc/girotron-netinit` (GT-S56): `repor_log()` (sobe
         `/service/log -dev /dev/klog` + `/usr/bin/syslogd` se faltar
         `/var/log/messages`), `mensagens_rede` diz quando o ficheiro falta e
         aceita maiusculas (`RTL8169:`), `inet:` e `eth_` (120 linhas),
         `rasto_driver()` (`tail -n 12` do rasto) no fim do log (SEM-DRIVER,
         SEM-IP e VALIDADO), 16 (EBUSY) do `inet` derruba e sobe outra vez (o
         inet so' le o `/etc/inet.conf` no arranque) e a prova do DL_CONF passa
         a 20 s.
    - Ensaios S56 (QEMU Windows, perfil do HP, `-smp 1`, NIC e1000;
      `_tools/tmp-s56-netdiag.py` + `_tools/tmp-s56/run-qemu.ps1`; serial
      `_tools/tmp-s56/qwin-s56/ser.txt`): `procs` com `random/pty/uds/ipc/log/
      printer/update/cron/syslogd`; `log/syslogd presente`; rasto do rtl8169
      visivel (no QEMU sem placa: `pci_first_dev sem dispositivo` ->
      `DL_CONF -> ENXIO`); `e1000` OK -> DHCP -> `CONFIGURADO ip=10.0.2.15`
      (57 s).  Observacao: agora aparece `PM: coredump signal 6 for <pid>
      / girotron` ~90 s depois do desktop (filho da sonda de volumes) -- a
      confirmar no HP.
    - **Entregavel S56**: sha256
      `9341d28c908c7e21c27402f701df6e816708ba420282cfd86f400ca3f1f32697`
      (S54F em `.img.s55-bak`); `service/rtl8169` `35111a6e...` (72 313 B),
      `etc/girotron-netinit` `34723f50...` (42 504 B), `usr/etc/rc.local`
      `df63150c...` (112 170 B), `etc/system.conf.d/rtl8169` `2805d581...`
      (859 B).  Suite: 269 testes, 2 falhas pre-existentes.  Diario:
      `_tools/S44-DIAGNOSTICO-REDE.md` sec. 22.
