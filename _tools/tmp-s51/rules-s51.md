## `devmand`: nao e' um `service`; repor no netinit (REGRA, 2026-12-25, S51)
- O `devmand` e' lancado pelo `rc.local` (`/bin/sh /etc/girotron-devmand-run
  &`, rc.local:1254).  O supervisor faz `wait`, escreve
  `/var/run/girotron-devmand.status` (`EXECUTANDO pid=N` / `TERMINOU pid=N
  exit=N`) e **sai**: quando o devmand morre ninguem o repoe e o
  teclado/rato USB ficam sem gestor (HP, 18:45:35, `could not open event file
  /sys/events`).
- O netinit tem `repor_devmand()` (GT-S51), chamada antes do 1.o candidato:
  pid vivo -> `devmand vivo (pid=N)`; morto e `/sys/events` legivel ->
  relanca UMA vez e espera ate' 4 s (`devmand reposto (pid=N)`); `/sys/events`
  ilegivel -> `reposicao adiada`, sem tentar.  Nunca `service up
  /service/devmand` (nao existe).
- Nao meter laco de reinicio no `/etc/girotron-devmand-run` (tem teste e
  estado proprio de diagnostico) sem pedir.

## `denied request 53` = `SYS_EXIT`: nao e' o `exit()` dos drivers nem o
## SIGTERM do `inet` (REGRA, 2026-12-25, S51/S52)
- 53 = `SYS_EXIT` (`include/minix/com.h`); `kernel/system.c:112` nega quando o
  bit nao esta' em `s_k_call_mask`.  `exit()`/`_exit()` de um servico SEF e'
  `sef_exit()` (`lib/libsys/sef.c:237`): `sys_exit()` + `for(;;) {}` +
  `Warning: system service N couldn't exit`.
- **Ja' excluido**: (a) `exit()` no SIGTERM dos drivers de rede (GT-S48/S50);
  (b) handler por omissao do SEF no `inet` (GT-S51: `inet_cb_signal_handler`);
  (c) falta do bit `EXIT` nos `.conf` de rtl8169/e1000/rtl8139/virtio_net/inet
  (S52: mesmo com o `/bin/service` novo com `EXIT` no `system_tab[]` o
  `denied` manteve-se, `from 163890`).
- O `denied` so' aparece com `rede` (o arranque limpo nao tem nenhum) e cai
  sempre ~12-16 s depois do `DL_CONF ENXIO` do candidato que falha, dentro do
  `derrubar_driver()`.
- **Nao repetir a tentativa S52** (imagem revertida): o `/bin/service` da
  imagem nao conhece `EXIT` (`service: warning: do_system: ignoring unknown
  call 'EXIT'`) e os `.conf` gerados em `_tools/tmp-s49/` nunca entraram.
- Para o identificar: o procfs imprime o endpoint (`fs/procfs/pid.c:99`,
  `p_endpoint`); o kernel (`kernel/system.c:112`) podia imprimir
  `caller->p_name` -- pedir antes de tocar no kernel.
- Ver `_tools/S44-DIAGNOSTICO-REDE.md` sec. 16 e 17.
