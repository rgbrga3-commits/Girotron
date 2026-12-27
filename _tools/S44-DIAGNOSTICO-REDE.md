# S44 — Rede: porque o `inet`/`rede` acaba em `SEM-IP` (2026-12-22)

Diário técnico dos ensaios S44 (QEMU com o perfil do alvo: q35, Opteron_G5 sem
AVX/FMA, ati-vga, pci-ohci, usb-kbd+usb-mouse), feitos com uma imagem de ensaio
que **não** toca na entregável.

Ferramentas usadas (todas em `_tools/`):

| ficheiro | para que serve |
| --- | --- |
| `tmp-make-s44-diagimg.py` | monta `downloads/tmp-s44-diag.img`: rc.local com o bloco de diagnóstico, `ethprobe` em `usr/bin/ps`, drivers novos em `service/e1000` e `service/rtl8169` |
| `tmp-qemu-s44.sh` | arranca o QEMU (nome `GiroTronHP44`, QMP 5584, serial `/tmp/s44.ser`, pcap `/tmp/s44.pcap`); trocar `-device e1000`/`rtl8139` na linha 16 |
| `tmp-s44-ethprobe.c` | sonda: `GET_CPUINFO` (canário), `pci_init()`+lista PCI, `open /dev/eth0` + `NWIOGETHSTAT`, `/dev/ip0` + `NWIOGIPCONF` |
| `tmp-vga-text.py` | lê o texto VGA (0xB8000) por QMP (não serviu: memória a `0xff`, o desktop já está em VBE) |
| `tmp-qmp-hmp.py`, `tmp-nm-find.py` | `info registers` por QMP e símbolo mais próximo no `nm` do kernel |
| `tmp-patch-tscutil.py`, `tmp-tsc16.py`, `tmp-build-netdrv-fix.sh` | correção do `libsys` e reconstrução do `e1000`/`rtl8169` |
| `tmp-list-net.py`, `tmp-cat-ramroot.py`, `tmp-dump-ramroot.py` | ler o conteúdo da RAM-root sem arrancar o MINIX |

## 1. O que se provou

1. **`service -c up /service/e1000` respondia 215 (`EDEADEPT`)**: o driver
   `e1000` morria durante a inicialização. O `RS` responde `EDEADEPT` a um
   `service up` cujo serviço morre antes de completar o `init`
   (`late_reply(rp, EDEADEPT)` em `minix/servers/rs/manager.c`, no ramo
   `RS_EXITING`).
2. **A causa é o `GET_CPUINFO` do `libsys`**:
   - `minix/lib/libsys/arch/i386/tsc_util.c` declara
     `struct cpu_info cpu_info[CONFIG_MAX_CPUS]` com `CONFIG_MAX_CPUS = 1`
     (o kernel tem `CONFIG_SMP` -> `CONFIG_MAX_CPUS = 4`, `kernel/kernel.h`);
   - `sys_getcpuinfo(dst)` = `sys_getinfo(GET_CPUINFO, dst, 0, 0, 0)` — sem
     `val_len`, logo o kernel não faz o teste `length > val_len`;
   - `do_getinfo` (`kernel/system/do_getinfo.c`) copia
     `sizeof(cpu_info)` = 4 × `sizeof(struct cpu_info)` = 4 × 16 = **64 bytes**
     para um buffer de **16** -> 48 bytes escritos fora do buffer, na pilha do
     chamador;
   - o `e1000` chama `tsc_calibrate()` no `sef_cb_init_fresh()`
     (`drivers/net/e1000/e1000.c:142`), logo depois do `env_parse` e antes do
     `netdriver_announce()` -> morre no arranque.
3. **Com o `libsys` corrigido (buffer de 16 entradas = 256 B e `val_len`
   explícito) o `e1000` fica vivo**: `service -c up` = 0 e o segundo `up` = 16
   (S44L, 2026-12-22 16:01 GMT).
4. **O `rtl8169` (Ethernet do HP EliteDesk 705 G1, 10ec:8168) tem o mesmo
   defeito no caminho do `DL_CONF`**: `micro_delay()` em
   `drivers/net/rtl8169/rtl8169.c` (linhas 375, 394, 434 e 996 — `mdio_read`,
   `mdio_write` e o reset) -> `micro_delay()` chama `tsc_calibrate()` -> mesma
   escrita fora do buffer. O `rtl8139` não é afetado (as chamadas a
   `micro_delay` estão comentadas, linhas 2172 e 2205).
5. **O `pci` está vivo** durante a ativação: `service -c up /service/pci` = 16.
6. **O `ifconfig -I /dev/ip0` responde** ("Host address not set") -> o `inet`
   está de pé e atende o `/dev/ip0`. O que não fecha é o `DL_CONF` com o driver.
7. **O `dhcpd` só diz `Nothing more to do! Starting over...`** porque
   `opendev(np, FT_ETHERNET, 1)` faz `ioctl(NWIOGETHSTAT)` com `alarm(1)`
   (`commands/dhcpd/devices.c`); se o driver não responder em 1 s o `ioctl`
   devolve `EINTR`, o `dhcpd` conclui que "não é Ethernet" e fica sem redes.
8. **A ordem não é o problema**: subir o `inet` antes do driver (S44K) dá
   exatamente o mesmo comportamento (o `DSF_INITIAL` do DS entrega o evento).
9. **`ethprobe` como processo comum não serve para testar o `pci`**:
   - `sys_getinfo(GET_CPUINFO)` -> `-210` (`ECALLDENIED`), porque um processo
     comum não tem `s_k_call_mask` de serviço;
   - `pci_init()` -> `panic: unable to obtain label for 'pci': -12`
     (`ENOMEM` do `cpf_grant_direct` no `do_invoke_ds`), por não ser serviço.
   Para a próxima volta: dar-lhe um `/etc/system.conf.d/ethprobe` e correr
   `service -c up /usr/bin/ps -label ethprobe`, com a saída para
   `/tmp/ethprobe.log` (os serviços escrevem no console do RS, não no serial).

## 2. O que ainda não fecha

Com o driver **vivo** (e1000 corrigido em S44L/S44M, rtl8139 em S44F..K) o
`ioctl(NWIOGETHSTAT)` sobre `/dev/eth0` continua pendurado (o `ethprobe` é
morto ao fim de 8–10 s), ou seja o `DL_CONF` do `inet` não completa. Suspeitos,
por ordem:

1. o driver fica preso no primeiro `pci_*()` do caminho do `DL_CONF`
   (`pci_init` -> `ipc_sendrec(pci_procnr, BUSC_PCI_INIT)`, `pci_first_dev`,
   `pci_reserve`) — o `pci` está vivo mas pode não estar a responder (ACL do
   RS: `pci_set_acl` precisa de lugar em `pci_acl[NR_DRIVERS]`; ou o `pci`
   preso no seu próprio init/ACPI);
2. o driver fica preso/responde mal no `init_hw` (reset/EEPROM com
   `micro_delay`, IRQ, etc.).

Experimento decidido (S44N): `ethprobe` como **serviço** com
`/etc/system.conf.d/ethprobe` (ipc `SYSTEM pm rs log tty ds vm pci inet vfs`,
`system GETINFO UMAP IRQCTL DEVIO`), saída para `/tmp/ethprobe.log` via
`freopen` (o `service -args` passa variáveis de ambiente), e no diagnóstico:

```
service -c up /usr/bin/ps -label ethprobe -args ETHPROBE_LOG=/tmp/ethprobe.log
cat /tmp/ethprobe.log
```

Se o `pci_init()` ficar preso no log, o culpado é o serviço `pci`; se
atravessar `pci_init`/`pci_first_dev` e mostrar a lista, o problema está no
`init_hw` do driver.

## 3. Correção aplicada nesta volta (para a entregável)

Fonte (em `/root/minix-src`, a cópia de trabalho do WSL):

- `minix/lib/libsys/arch/i386/tsc_util.c`:
  `CONFIG_MAX_CPUS 1` -> `16` e
  `sys_getcpuinfo(&cpu_info)` -> `sys_getinfo(GET_CPUINFO, cpu_info, sizeof(cpu_info), 0, 0)`;
- `minix/fs/procfs/cpuinfo.c`: a mesma troca no `sys_getcpuinfo` (o `procfs`
  também lê `cpu_info[c < machine.processors_count]`).

Reconstrução: `sh _tools/tmp-build-netdrv-fix.sh` (patch idempotente +
`nbmake-i386` no `libsys`, `e1000` e `rtl8169`).

> **Cuidado com o objdir**: o objdir real é `/root/minix-src/obj` — os
> binários ficam em `/root/minix-src/obj/minix/...`. As pastas `obj/` dentro
> de cada diretório de código estão paradas em 9 de novembro; usar essas foi o
> erro que fez o primeiro teste do `e1000` parecer "sem efeito".

Binários que entraram no `Make-Llama2Image.sh`:
`service/e1000` (sha256 `79ae401a…`, 62330 B) e `service/rtl8169` (67564 B).

## 4. Estado da rede na sonda do operador

`SEM-IP driver=rtl8169 modo=dhcp` continua possível enquanto o `DL_CONF` não
fechar; com esta volta, pelo menos:
- o `e1000` deixa de morrer (215) e passa a ficar vivo;
- o `rtl8169` deixa de corromper a pilha no `micro_delay` do `DL_CONF`.

## 5. Ensaio S44N — `ethprobe` como serviço (em curso)

- `_tools/tmp-s44-ethprobe.c`: `freopen(getenv("ETHPROBE_LOG"), "w", stdout)` +
  `setvbuf(..., _IONBF, ...)` (sem buffer, para o que já foi escrito aparecer
  mesmo que o processo fique preso);
- `_tools/tmp-s44-ethprobe.conf` = `/etc/system.conf.d/ps` na imagem de ensaio:
  `service ps { type net; system GETINFO UMAP IRQCTL DEVIO; pci device
  10ec:8139; pci device 8086:100e; pci device 10ec:8168; ipc SYSTEM pm rs log
  tty ds vm pci inet vfs; };`
  (o `service` procura a configuração em `/etc/system.conf.d/<nome-do-binário>`
  — daí "ps", porque o binário é `/usr/bin/ps`);
- bloco no `rc.local` da imagem de ensaio:
  ```
  service -c up /usr/bin/ps -args ETHPROBE_LOG=/tmp/ethprobe.log
  cat /tmp/ethprobe.log
  ```
  e depois `e1000`, `inet`, `dhcpd -d3` como no S44M;
- `_tools/tmp-s44-watch.sh` / `_tools/tmp-s44-dump.sh` — arrancam o QEMU e vão
  copiando o serial para `_tools/tmp-s44ser.txt` (a sessão WSL termina o QEMU
  quando o cliente `wsl.exe` sai, por isso o watcher mantém a sessão viva).

## 6. S44R..S44U — a causa real: ABI de `phys_bytes` (64 vs 32 bits)

### 6.1 Porque o rasto 0xE9 do S44P ficava vazio
Sem linhas `io` no `system.conf` o `service` deixa `rss_nr_io = 0`
(`memset(&config, 0, ...)`) e o RS liga `CHECK_IO_PORT` com **zero faixas**
(`servers/rs/manager.c`, `edit_slot`); o kernel recusa entao **todo** o
`sys_devio` (`kernel/system/do_devio.c`: `port 0x.. not allowed`, EPERM).
Para o canal funcionar o bloco do servico precisa de `io e9:1;`
(`_tools/tmp-s44-e1000-io.conf`). Nota: o `pci_reserve_a` ja' da' ao driver a
faixa de I/O do BAR (`sys_privctl(SYS_PRIV_ADD_IO)`), logo o 0xE9 era o unico
caso especial.

### 6.2 S44R: o bloco de diagnostico a correr durante o boot do PCI
O `desktop.ready` aparece antes do fim do `rc.local`; o bloco correu enquanto o
`/service/pci` subia. O `service -c up /service/e1000` foi parar a
`publish_pci_set_acl` (RS, `manager.c`) com o `pci` ainda a arrancar: o RS
ficou preso e **todos** os `service up` seguintes deram 124 (timeout),
incluindo o `/service/pci` do rc.local. Cura (S44S): esperar que
`/var/run/girotron-pci.lock` desapareca antes de comecar.

### 6.3 S44S: rasto do e1000 (0xE9 ja' funciona)
```
E1K BOOT / announce / announce ok / LOOP
E1K msg 512 (= DL_CONF) / dl_conf / pci_init / pci_init ok
E1K first_dev / devind 2 / devname / reserve / reserve ok
E1K irq/bar / bar base=-21495808 (0xfebd8000) / bar size=131072 / ioflag=0
E1K vm_map / E1K vm_map r=-22   <-- EINVAL
```
`-22` = EINVAL -> `vm_map_phys(SELF, 0xfebd8000, 131072)` devolveu
`MAP_FAILED` -> `panic("failed to map hardware registers from PCI")` -> o RS
reincarnou o driver -> ciclo BOOT->DL_CONF->panic. O inet fica a espera para
sempre e `eth_ioctl(NWIOGETHSTAT)` fica suspenso em `EPF_GOT_ADDR`
(`net/inet/generic/eth.c:342`), que e' o "ioctl pendurado" do dhcpd/ethprobe.

### 6.4 A causa: duas ABIs na mesma imagem
- O `VM` **da imagem** (`service/vm`, 147227 B, sha `75e6de83...`) le' `len` em
  `0x10(%ebx)` -> struct `mess_lsys_vm_map_phys` com `phys_bytes` de **32 bits**.
- O `VM` do `/root/minix-src/obj` (`914bf623...`) le' `len` em `0x14(%ebx)` ->
  `phys_bytes` de **64 bits** (`minix/include/minix/type.h`:
  `#if defined(__i386__) typedef uint64_t phys_bytes`, alterado em 2026-12-04).
- Os drivers reconstruidos no `/root/minix-src` (S44H..S44M) usavam o layout de
  64 bits -> o VM da imagem lia `val_len = 0` -> `do_map_phys` devolvia EINVAL
  antes de qualquer verificacao de permissao.
- A imagem entregavel (guia `girotron-15b-eolita-noscan.img`, 2026-12-13) veio
  da arvore **`/root/minix-nonpae-fix-ps2`** com objdir
  **`/root/obj.i386-nonpae`** (`phys_bytes = unsigned long`), onde o
  `tsc_util.c` ainda tinha o bug de origem (`CONFIG_MAX_CPUS 1`,
  `sys_getcpuinfo` sem `val_len`).

### 6.5 Correcao na arvore certa (S44T)
- `_tools/tmp-patch-tscutil-nonpae.py` — o mesmo fix do GET_CPUINFO
  (`CONFIG_MAX_CPUS 16` + `sys_getinfo(GET_CPUINFO, cpu_info,
  sizeof(cpu_info), 0, 0)`) aplicado a
  `/root/minix-nonpae-fix-ps2/minix/lib/libsys/arch/i386/tsc_util.c`.
- `_tools/tmp-build-netdrv-nonpae.sh` — recompila com
  `/root/obj.i386-nonpae/nbmake-i386` (wrapper que mapeia a arvore para o
  objdir): `libsys.a` 188284 B; `e1000` 62300 B sha `229526a1...`; `rtl8169`
  67436 B sha `0b525c9d...`. Confirmado por `objdump` no `tsc_calibrate`:
  `sub $0x128,%esp` + `movl $0x100,0x8(%esp)` (buffer 256 B, `val_len=256`).
- `_tools/tmp-make-s44-diagimg.py` — passa a injetar os drivers de
  `/root/obj.i386-nonpae/...`, espera pelo fim do PCI e poe `io e9:1`.

### 6.6 S44T/S44U — em aberto
Com os drivers da arvore da imagem: `S44 ret[/bin/service -c up /service/e1000
-args instance=0]=215` (EDEADEPT) — o driver volta a morrer no arranque.
`_tools/tmp-s44u-build.sh` instrumentou esse `e1000` (trace 0xE9) e o relatorio
sai por `_tools/tmp-s44v-report.sh` -> `_tools/tmp-s44v-report.txt`.
Suspeita: o kernel da imagem e o `sys_getinfo` com `val_len` (com o libsys do
minix-src, de 64 bits, o `tsc_calibrate` passou e o driver chegou ao DL_CONF).

## 7. S44W..S44AD — segunda causa raiz: o link usava um `libsys.a` antigo

### 7.1 S44Z: o rasto mostrou que o `sys_getinfo` esta' bem
Marcas novas no `e1000` (via `tmp-s44r-e1000-trace.py`, bloco em
`sef_cb_init_fresh`):
```
E1K BOOT
E1K getcpuinfo r=0     <- sys_getinfo(GET_CPUINFO, buf256, 256, 0, 0) = OK
E1K gethz r=0
E1K hz=60
E1K freq=395049981     <- lixo: li ci+12 (flags[1]); o freq e' ci+4
```
O `sys_getinfo` **funciona** e o driver morre **antes** de `E1K announce` --
ou seja, dentro do `tsc_calibrate()` que o `e1000` tem ligado.

### 7.2 A prova no binario (`objdump`)
`objdump -d /root/obj.i386-nonpae/minix/drivers/net/e1000/e1000`:
```
0804aac0 <tsc_calibrate>:
 804aac3: sub $0x38,%esp        <- buffer de 16 bytes (CONFIG_MAX_CPUS 1)
 804aae0: movl $0x0,0x8(%esp)   <- val_len = 0
 804aae8: lea -0x18(%ebp),%eax
```
Era o `tsc_calibrate` **antigo**: `val_len=0` faz o kernel saltar a
verificacao E2BIG (`do_getinfo.c:233`) e copiar `sizeof(cpu_info)` do kernel
(4 CPUs x 16 = 64 B) para um buffer de 16 B -> 48 B fora da pilha -> o driver
morre no arranque (RS 215).

### 7.3 Porque: `DESTDIR` partilhado com o build antigo
O log do link (`/tmp/nonpae-e1000.log`):
```
i586-elf32-minix-gcc --sysroot=/root/minix-src/obj/destdir.i386 \
  -L /root/minix-src/obj/destdir.i386/usr/lib -static -o e1000 e1000.o \
  -nodefaultlibs -lnetdriver -lsys -ltimers -lsys -lminc
```
O wrapper `/root/obj.i386-nonpae/nbmake-i386` tem
`DESTDIR='/root/minix-src/obj/destdir.i386'` (partilhado com o build do
minix-src). Esse `usr/lib/libsys.a` era de **Dec 5 17:47** (188268 B) e tinha
o `tsc_calibrate` antigo (`sub $0x38,%esp`, `val_len=0`). O `libsys.a` corrigido
(188284 B, 19:49) ficou em `/root/obj.i386-nonpae/minix/lib/libsys/` e **nunca
entrou no link** -- por isso o `objdump` ao `.o` da libsys "parecia" correcto.

### 7.4 Correcao (S44AD: `_tools/tmp-s44ad-build.sh`)
1. backup: `destdir.../usr/lib/libsys.a` -> `libsys.a.s44ad-bak`
2. `cp /root/obj.i386-nonpae/minix/lib/libsys/libsys.a` para o destdir
3. `rm` do binario + `nbmake-i386` em `e1000` e `rtl8169`

Resultado (20:58):
- `e1000` 62300 B sha `c9fd8c15a87deaa5471434a8a05538e94eed6395ab6424bc3642415b7ffede40`
  com `tsc_calibrate`: `sub $0x128,%esp` + `movl $0x100,0x8(%esp)` +
  `lea -0x108(%ebp),%eax` (buffer 256 B em `-0x108(%ebp)`, `freq` em
  `-0x104(%ebp)` = offset 4, porque `struct cpu_info` i386 e' 4x u8 + freq +
  flags[2] = 16 B).
- `rtl8169` 67468 B sha `034bc940bce3726700bd3f286295b06e5d74bb96f3e30f01a7d086f405070758`

**Regra para o futuro**: qualquer alteracao a `lib/libsys` so' chega aos
binarios depois de copiada para `/root/minix-src/obj/destdir.i386/usr/lib/`
(ou de um `nbmake-i386 install`); o `libsys.a` do objdir nao e' o que o linker
usa.

## 8. S45 (2026-12-23): o "A-LIGAR" eterno e a escolha do driver sem prova

### 8.1 O que o operador reportou
Depois do fix do `libsys` (S44), na imagem entregavel: `rede`/`inet` no
console/Shell deixava o estado em **"A ligar"** em varias tentativas, sem
nunca chegar a `CONFIGURADO` nem a `SEM-IP`.

### 8.2 O que se verificou na imagem entregavel (Python do Windows)
- `etc/girotron-netinit` = `fd4a7256...` (20 690 B) = o do repo -> o script
  nao era a versao errada;
- `usr/etc/rc.local` 108 945 B `59a01fed...`, `service/e1000` `c9fd8c15...`,
  `service/rtl8169` `034bc940...` (os mesmos do S44AG);
- `etc/inet.conf` de base = `psip0 { default; };`; o `/etc/rc` define o PATH
  completo (inclui `/usr/bin`: `dhcpd`, `ifconfig`, `sed`, `awk` presentes).

### 8.3 Causa (no proprio `girotron-netinit.sh`)
1. Sem `/proc/pci` (o procfs nao e' montado nesta imagem) o netinit tentava a
   lista cega `rtl8169 e1000 rtl8139 virtio_net`.
2. `try_driver` aceitava `0|16` do `service -c up` como "driver activo", mas
   um driver de rede do MINIX **anuncia-se antes de tocar no hardware** (fica
   em `netdriver_receive` a' espera do DL_CONF) -> num QEMU com `e1000` o
   `rtl8169` "subia" (0) e era escolhido; o `inet` ficava preso no DL_CONF e o
   `ifconfig -I /dev/ip0` bloqueava no ioctl -> `SEM-IP driver=rtl8169`.
3. O percurso ate' esse estado durava ~1 minuto e, nesse intervalo, o lock
   (`/var/run/girotron-net.lock`, 120 s no `net_activate`) **ignorava** todos
   os `rede`/`inet` seguintes: o operador repetia o comando e via sempre o
   mesmo "A-LIGAR".

### 8.4 Correcao (S45, `minix/releasetools/girotron-netinit.sh`)
- **lock por PID**: o netinit grava `$$` em `/var/run/girotron-net.pid`; se o
  lock existir e o PID ja' nao existir, o lock e' obsoleto e e' removido (sem
  ficheiro de PID mantem-se o comportamento conservador);
- **progresso**: `net_progress "..."` publica `A-LIGAR <passo>` no
  `/var/run/girotron-net.status` (o desktop classifica `A-LIGAR*` como amarelo)
  e ecoa no serial;
- **prova do driver (DL_CONF)**: `inet_apontar` (escreve o `/etc/inet.conf`,
  derruba o inet de uma tentativa anterior e sobe-o) + `dl_conf_probe`
  (`ifconfig -I /dev/ip0` em segundo plano com tecto de 4 s: se ficar preso no
  ioctl, o driver nao corresponde a placa). Em falha: `derrubar_driver` (inet +
  driver, limpa `.driver`/`inet.started`) e passa ao seguinte;
- o `try_driver` deixou de gravar `net_driver`/`/var/run/girotron-net.driver`
  (so' depois de VALIDADO);
- mantidas as strings que `_tools/tests/test_girotron_netinit.py` verifica.

### 8.5 Estado (a validar no QEMU quando o WSL voltar)
- `bash -n` / `sh -n` -> 0;
- `test_girotron_netinit.py`: os testes de inspeccao OK; as falhas de execucao
  sao do ambiente (o `sh` do Git Bash no Windows nao aceita os caminhos
  `C:\...` que o teste injeta -- o ficheiro original falha exactamente o
  mesmo);
- imagem entregavel reconstruida com o netinit novo
  (`etc/girotron-netinit` 23 909 B sha
  `924caa619cb03711c7e1e13717a50a8e6dd363637f99be0fd0a1a45115075e96`), backup da
  anterior em `downloads/*.img.s44bak`; imagem sha256
  `e3dabbb2ad8e383d3a8e5b16c29c88c05a781948217422c8e992eabc6767aa26`;
- **pendente**: ensaio no QEMU do WSL (`_tools/tmp-s45-netdiag.py` ->
  `_tools/downloads/tmp-s45-netdiag.img`), que corre o netinit a pedido como o
  `rede` do console e mostra o log no serial.

### 8.6 Nota de ambiente (2026-12-23)
O WSL deste PC esteve avariado: `wsl.exe` crashava com `0xC0000409`
(`ucrtbase.dll`) e `bash.exe` com `0xC0000005`; sem admin nao se reinicia o
`LxssManager`. O QEMU 11.1 do Windows (sem WHPX) arranca a imagem so' ate' ao
`VBE linear framebuffer: mode 0x144 1024x768x32` e fica num `micro_delay` do
kernel (serial vazio, sem desktop em 6 min) -> nao serve para validar.

**ATUALIZACAO (mesmo dia, a seguir)**: era o `-smp 4`. Com `-smp 1` o QEMU 11.1
do Windows ARRANCA a imagem ate' ao desktop -- ver sec. 10.

## 9. S45 (2026-12-23, 2.a parte): "blindagem USB" (pedido do operador)

O operador escolheu, para a lentidao, "blindar o USB/pendrive: nenhum
varrimento nem espera por pendrive antes do desktop (reforcar a politica de
2026-12-12)".

- Ja' existia (2026-12-12/13): `girotron_boot_usb_probe=no` por omissao (o
  varrimento de 300 s e o worker 20 x 90 s so' correm com `=yes`),
  `auto-usb0` -> `/dev/c0d0`, `girotron_hdc` fora do boot, USB do Eolita so' no
  F5.
- Faltava: o **worker USB** (devmand + PCI + usbd) arrancava em paralelo com o
  `start_hdc_startup` logo apos o `girotron.desktop.ready`; o usbd enumerava o
  pendrive (~50 s/operacao no OHCI) enquanto o `at_wini`/`ahci` tomavam o disco.
- Correcao (rc.local): gate pelo veredicto em
  `/var/run/girotron-hdc-boot.status` (tecto 90 s; excecoes: usb-io-test,
  `girotron_boot_usb_probe=yes`, HDC `/dev/usb_diskN`) + `auto-usb0` retirado
  do `case "$bootlog_hdc_device"` do worker do boot-log.
- Sem deadlock: `start_hdc_startup` chama o `start_pci_service` por si (lock
  `/var/run/girotron-pci.lock`, tecto 45 s).
- Ficheiros: `minix/releasetools/girotron-15b-rc.local` (111 078 B, sha
  `8891ae96…`), `_tools/tests/test_girotron_blindagem_usb.py` (6 OK), imagem
  entregavel sha256
  `e3dabbb2ad8e383d3a8e5b16c29c88c05a781948217422c8e992eabc6767aa26` (backup
  `.img.s45a-bak`). Diario: `USB-ERROS-E-RESOLUCOES.md` §48.

### Nota S45: o bloco PCI (`drv=`) restaurado
A primeira reescrita do netinit trocou a variavel do `while read -r pci_id pci_driver` de `drv` para `inv`, e o `_tools/tests/test_girotron_net_pci.py` (que extrai esse bloco tal e qual) passou a falhar em 4 testes. Bloco reposto na forma original (`drv=` / `while read -r pci_id pci_driver; do` / `done </etc/girotron-net-pci`); o `drv` lembrado em `/var/run/girotron-net.driver` guarda-se em `inv_drv` e repoe-se se o inventario nao casar. Verificado a parte, com caminhos POSIX (`_tools/tmp-s45-pci-probe.py`): 4/4 (rtl8169, e1000, vazio, virtio_net). No Windows as 3 falhas do teste oficial sao do `sh` do Git Bash com caminhos `C:\...` (o ficheiro original falha exactamente o mesmo).

## 10. S45 (2026-12-23): validacao no QEMU do Windows com `-smp 1`

O §8.6 dizia que o QEMU 11.1 do Windows nao passava do VBE. **Era o `-smp 4`**:
com `-smp 1` o perfil do alvo (q35, Opteron_G5 sem AVX/FMA, ati-vga, e1000,
pci-ohci+kbd+rato) ARRANCA ate' ao desktop. Harness novo:
`_tools/Test-GiroTron-WinQemu.ps1` (arranca, espera pelos marcos do serial,
screendump pelo monitor TCP, mata o QEMU e escreve `resumo.txt`).

Ensaio (imagem entregavel sha256 `e3dabbb2...`, 210 s, saida em `_tools/tmp-qwin/`):
- serial (293 linhas, 12 996 B; copia em `_tools/tmp-s45/qwin-ser.txt`):
  `rc.local started` -> `HDC aguardando desktop` -> `launching desktop` ->
  `waiting for HDC startup before USB boot log`; depois do `desktop.ready`:
  `iniciando input: ativo`, `iniciando teclado pckbd: ativo`, `iniciando PCI`,
  `iniciando at_wini: ativo`, `iniciando ahci: ativo`, `ahci ativo (SATA)`,
  `ahci dono do /dev/c0d0; particoes a pedido (Eolita)`,
  `drivers de disco ativos; girotron_hdc nao arranca no boot`,
  `HDC startup worker exited (239)`,
  **`blindagem USB: usbd aguardou o disco 0s (HDC=indisponivel (worker exit 239))`**,
  `ensuring USB device manager is available`, PCI `init_complete=0`,
  `starting USB host controller`, OHCI: enumeracao completa,
  `usb_hid log linhas=22 teclado=1 rato=1 configurados=2`,
  `rato USB nos: /dev/usb_mouse4; mousemux=presente`,
  `entrada kbdmux=presente mousemux=presente`, `USB boot-log worker exited (239)`.
- screendump (`_tools/tmp-s45/qwin.ppm` -> `.png`, 1024x768): **o protetor de
  ecra' do GiroTron** ("GiroTron - protetor de ecra (@9). Teclado ou rato para
  voltar.") -> o desktop arrancou e o ciclo esta vivo.
- A ordem prova a blindagem: o `at_wini`/`ahci` dao o veredicto ANTES de o usbd
  arrancar, pelo que o pendrive deixa de competir com a montagem das particoes.
- O `HDC startup worker exited (239)` / `indisponivel (worker exit 239)` e' a
  "cosmetica" ja' conhecida do §47.5; os drivers (`at_wini`/`ahci`) ficam de pe e
  o Eolita le' as particoes a pedido.
- **2.o ensaio com o harness** (`_tools/tmp-qwin/`: `ser.txt` 237 linhas, copia
  em `_tools/tmp-s45/qwin-ser-run2.txt`; `shot.png` 1024x768; `resumo.txt`
  2820 B): mesmo resultado -- `iniciando input: ativo` -> `at_wini: ativo` ->
  `ahci ativo (SATA)` -> `drivers de disco ativos` -> `blindagem USB: usbd
  aguardou o disco 0s` -> `ensuring USB device manager is available` ->
  `USB HCD/devman/URB ready after 0s`; screendump = protetor de ecra'.
  Neste ensaio o `BOOT.CFG` da imagem traz `girotron_usb_controller=ehci+ohci`:
  o usbd tenta o EHCI (`forced USB host controller ehci not available`), passa
  ao OHCI (`OHCI: root port 2 connected`, `Starting USB device enumeration`) e o
  tempo do ensaio (210 s) acabou antes de o `usb_hid` registar (`usb_hid ainda
  sem log (nenhum driver HID lancado)`). E' a instabilidade OHCI/PS2 que fica
  por tratar (pedido do operador, opcao 3 do menu).

## 11. S46 (2026-12-23, 3.a parte): o `SEM-IP` do HP -- o `-label` do driver

Queixa do operador (imagem `e3dabbb2`): `rede`/`inet` no console/Shell continua
a acabar em `SEM-IP driver=rtl8169 modo=dhcp` (HP EliteDesk 705 G1, 10ec:8168)
e o sistema fica lento (mousemux/kbdmux) durante/depois.

### 11.1 A causa: o inet espera `drv.net.<driver>_<instancia>`

- `net/inet/inet_config.c` (`read_conf`) le `/etc/inet.conf`
  (`eth0 <driver> <instancia> { ... };`) e calcula
  `sprintf(ecp->ec_label, "%s_%s", buf, word)` -> **`e1000_0`**, `rtl8169_0`;
- `net/inet/inet.c` (`ds_event`) recebe o evento DS `drv.net.<label>` e chama
  `eth_check_driver(label, endpoint)`; `net/inet/mnx_eth.c` so' manda o
  **`DL_CONF`** quando `strcmp(ecp->ec_label, label) == 0` (`eth_restart`).
  Sem DL_CONF o driver fica em `netdriver_receive` (a placa nunca e' tocada) e
  o inet fica sem endereco;
- o `girotron-netinit.sh` fazia `service -c up /service/<drv> -args instance=0`
  **sem `-label`**: o `commands/service/service.c` usa `progname` (basename =
  `e1000`) como label -> o DS publicava `drv.net.e1000`, que **nunca** casa com
  `e1000_0`.  O `/etc/usr/rc` do MINIX lanca os drivers de rede exatamente
  assim: `get_eth_labels` (devolve `<driver>_<instancia>`) e
  `up $driver -label $label -period 5HZ`.
- O `-label` so' muda o nome do servico no RS/DS; a configuracao
  (`/etc/system.conf.d/<binario>`) continua a ser lida pelo nome do binario
  (ver `USB-ERROS-E-RESOLUCOES.md`: "o `<nome>` vem do path do binario, nao do
  `-label`").
- Sem `-label` o `ifconfig -I /dev/ip0` respondia na mesma ("Host address not
  set": `get_ipconf` usa `O_NONBLOCK`/EAGAIN), o que manteve o erro escondido
  desde o S43.

### 11.2 Correcoes no `minix/releasetools/girotron-netinit.sh` (S46)

- `try_driver`: `service -c up "/service/$cand" -label "${cand}_0" -args
  instance=0`; `derrubar_driver` e o ramo `SEM-IP` usam `service down
  "${net_driver}_0"`;
- `dl_conf_probe` deixa de usar `ifconfig -I /dev/ip0` e passa a usar
  **`/usr/bin/hostaddr -e -E /dev/eth0`** (o mesmo `NWIOGETHSTAT` que o dhcpd
  faz em `opendev(FT_ETHERNET)`): com `EPF_GOT_ADDR = 0`
  (`net/inet/generic/eth.c`) o ioctl fica em `NW_SUSPEND` e o tecto (10 s)
  mata-o; com o DL_CONF fechado imprime o MAC do driver;
- `dhcpd -d1`: o dhcpd herda o stdout do netinit e regista no
  `/var/run/girotron-net.log` (`Broadcast DHCP DISCOVER`, `Nothing more to
  do! Starting over...`, etc.);
- no ramo `SEM-IP` o dhcpd e' morto (`kill -KILL` + `rm` do
  `girotron-dhcp.pid`): sem DL_CONF ficava em loop infinito (open `/dev/eth0` +
  `NWIOGETHSTAT` suspenso + `EINTR` do `alarm(1)`, a cada ~3 s) a competir com
  o VFS/RS.

### 11.3 Ensaio no QEMU do Windows (`-smp 1`, NIC `e1000`, imagem de ensaio)

`_tools/tmp-s45-netdiag.py` passou a injetar tambem o netinit do repo e a
esperar 60 s depois do `desktop.ready` (correr o netinit durante o rc.local
prendia o rc.local e o netinit no RS).  Bug do proprio script: o
`Path.write_text` do Windows escrevia **CRLF** no `rc-s45.local` e o `/bin/sh`
do MINIX nao tolera o `\r` -> imagem sem serial e ecra' preto; passou a
`write_bytes`.

Resultado (`_tools/tmp-s46/qwin-s46c/ser.txt`):
```
rede: driver rtl8169 (1/4)  -> DL_CONF nao fechou (driver sem placa)   [correto: nao ha Realtek]
rede: driver e1000 (2/4)    -> driver e1000 activo
DL_CONF: hostaddr respondeu (52:54:00:12:34:56)
driver=e1000 VALIDADO (DL_CONF ok)
dhcpd lancado (pid .., -d1)
/dev/eth0: Ethernet address is 52:54:00:12:34:56
/dev/eth0: Broadcast DHCP DISCOVER   (x3)
SEM-IP driver=e1000 modo=dhcp
```
`net.pcap` (`qwin-s46c`): DISCOVER (0.0.0.0:68 -> 255.255.255.255:67, chaddr
52:54:00:12:34:56) e **OFFER** (10.0.2.2:67 -> 255.255.255.255:68, yiaddr
10.0.2.15) com xid/chaddr iguais e checksums IP/UDP validos -- o servidor
responde.  **Em aberto**: o dhcpd nao aceita o OFFER (nao imprime `Got a DHCP
OFFER` nem manda REQUEST) -- falta saber se o e1000 entrega o RX ao inet neste
QEMU (interrupcao) ou se e' do caminho inet->dhcpd; no HP o log do netinit
(`rede` + F11 na sonda) dira' se o DHCP fecha com o `rtl8169_0`.

### 11.4 Entregavel

- `etc/girotron-netinit` 27 747 B sha
  `c30f147f99ecaf1d9cd97b286b112e5931d6b81d0ceebc53fc5a73701e2e7a82`;
- imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `983589c336cc4c6374bcf84bc4f291de0c58b8de8959693b79ad29cb09294c92`
  (396 361 728 B), backup da anterior em `.img.s46-bak` (`e3dabbb2...`, que
  era a do S45);
- `Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`;
- testes (WSL): `test_girotron_netinit` + `test_girotron_net_pci` +
  `test_girotron_blindagem_usb` = 26 OK (2 testes novos:
  `test_dl_conf_proof_uses_hostaddr_ethstat`, `test_dhcpd_debug_and_stop_on_sem_ip`);
- script de rebuild: `_tools/tmp-s46-netinit-img.py`; ensaio:
  `_tools/tmp-s45-netdiag.py`; copias do codigo MINIX usadas no diagnostico em
  `_tools/tmp-s46/` (`eth.c`, `mnx_eth.c`, `inet.c`, `inet_config.c`,
  `devices.c`, `dhcpd.c`, `ether.c`, `hostaddr.c`, `ifconfig.c`, `e1000.c`,
  `rtl8169.c`, `rtl8139.c`, `service.c`, `minix-usr-rc.txt`).

## 12. S47 (2026-12-24): a sonda do HP com o S46 -- `SEM-DRIVER`, o rtl8169 mudo
##     e o OFFER que o dhcpd nao recebe no QEMU

### 12.1 O que a sonda do HP (2026-12-24 01:03, imagem `983589c3`) mostrou

`/var/run/girotron-net.log` (664 B, o log inteiro):

```
== rede (pos-desktop): Thu Dec 24 01:01:59 GMT 2026 ==
ETAPA PCI: /proc/pci ausente e sem inventario anterior; pci NAO e' refrescado; sem montar procfs (lentidao); tentativa directa de drivers
a testar /service/rtl8169
a testar /service/e1000
driver e1000: exit=1
DRIVER-FALHOU driver=e1000 (DL_CONF nao fechou)
a testar /service/rtl8139
driver rtl8139: exit=1
DRIVER-FALHOU driver=rtl8139 (DL_CONF nao fechou)
a testar /service/virtio_net
driver virtio_net: exit=22
DRIVER-FALHOU driver=virtio_net (DL_CONF nao fechou)
SEM-DRIVER: nenhum driver ethernet passou o DL_CONF
SEM-DRIVER: sem inventario PCI (procfs nao montado); a lista cega nao validou nenhum driver
```

Tres factos novos:

1. **o rtl8169 nao deixou UMA linha** entre `a testar /service/rtl8169` e o
   candidato seguinte (nem `driver rtl8169: exit=...`, nem `DRIVER-FALHOU`);
2. `e1000`/`rtl8139` responderam `exit=1` e `virtio_net` `exit=22` -- **sem
   mensagem nenhuma** do `service`/RS (`>/dev/null` no `bounded`, ver 12.2);
3. o estado final passou a `SEM-DRIVER` (no S45 era `SEM-IP driver=rtl8169`),
   ou seja o rtl8169 **nao fechou o DL_CONF** no HP (o `-label` do S46 nao
   chegou a ser provado ali: o `up` do driver nao devolveu 0).

### 12.2 O que se apurou no codigo MINIX

- `commands/service/service.c`: o `-c` que o netinit passava **nao e' "ler a
  configuracao"** -- e' **`RSS_COPY`**: `edit_slot()` (servers/rs/manager.c
  ~1509) faz `read_exec(rp)` para o RS guardar uma COPIA EM MEMORIA do
  binario (leitura do ficheiro inteiro pelo VFS, servidor unico).  O
  `/etc/usr/rc` do MINIX lanca os drivers de rede SEM `-c`:
  `up $driver -label $label -args "instance=N" -period 5HZ` (e o `up` do
  `/etc/rc` e' `service $opt up /service/$service "$@"` com `$opt` vazio).
  A configuracao (`/etc/system.conf.d/<nome>`) e' sempre lida porque
  `req_config` nasce com `PATH_CONFIG` e `main()` chama
  `parse_config(progname, ...)` -> `do_config()`; se o `service <nome>` nao
  estiver no ficheiro, `do_config()` faz `exit(1)` ("service: service '%s'
  not found in '%s'") -- um dos caminhos possiveis para o `exit=1` do HP.
- `servers/rs/manager.c: publish_service()`: depois de publicar o label no DS,
  se o servico tem `pci_acl` (as linhas `pci device VVVV:DDDD;` de
  `/etc/system.conf.d/<nome>`) chama `pci_set_acl(&pci_acl)` (com
  `rsp_label = <label>` e `rsp_endpoint`) e, se o servidor PCI responder
  erro, **mata o servico** (`kill_service(rp, "pci_set_acl call failed", r)`)
  e devolve esse erro ao `service`.  E' o outro caminho para os `exit=1`
  (e1000/rtl8139 nao existem no HP -> o ACL pede 8086:100e / 10ec:8139 e nao
  ha dispositivo) e `exit=22` (virtio_net) -- **isso e' normal** com a placa
  ausente e nao indica avaria.
- `servers/rs`: `do_up` espera o "pronto" do servico com `RS_LATEREPLY`
  (`service` fica bloqueado ate' o driver se anunciar); `alloc_slot` cheio =
  ENOMEM (nao 1/22); `do_up` com label repetido = EBUSY (16, que o S43/S45
  tratava como sucesso).
- `commands/service/parse.c`: o unico patch GiRoTron e' a palavra `AI` na
  tabela de servicos nomeados (diff contra `parse.c.orig`).
- `/etc/system.conf.d` da imagem: `e1000`, `rtl8139`, `rtl8169`,
  `virtio_net`, `atl2`, `fxp`, `lance`, `hdaudio`, `usb_hid`, `usb_hub`,
  `usb_storage`, `usbd`, `ipc`; `/service/` tem os 4 drivers ethernet.

### 12.3 Correcoes no netinit (S47)

- `try_driver`: o `up` do driver passa a ser
  `/bin/service up /service/<cand> -label <cand>_0 -args instance=0 -period 5HZ`
  (sem `-c`, como o upstream), com `echo "up <cand>: ..."` ANTES e
  `echo "driver <cand>: exit=<n>"` DEPOIS -- **nenhum caminho de try_driver
  pode ficar mudo** como o rtl8169 do HP;
- **a saida do `service` vai para `/tmp/girotron-service.$$`** e as primeiras
  3 linhas para o log (`service(<cand>) disse:`) -- o erro do
  `parse_config`/`system.conf`, a resposta do RS e o "tempo esgotado" do
  `bounded` deixam de ir para `/dev/null`;
- tecto do `up` de 4 s para **12 s** (o `service up` espera pelo `RS_LATEREPLY`
  do driver; o rtl8169 no hardware real pode levar mais do que 4 s);
- um **124 (tecto) nao descarta o candidato**: o RS ja' lancou o driver e o
  `inet_apontar` + `dl_conf_probe` e' que decidem (`derrubar_driver` dos
  candidatos seguintes limpa o que ficou);
- falha rapida -> **2.a tentativa com `-c`** (RSS_COPY, o caminho do S46);
- `dl_conf_probe`: tecto de 10 s para **15 s**;
- candidato sem `/service/<cand>`: `echo "candidato <cand>: ... nao existe ou
  nao e' executavel"` em vez de `return 1` silencioso.

### 12.4 Ensaios no QEMU do Windows (`-smp 1`, NIC `e1000`)

`_tools/tmp-s47-netdiag.py dhcp` (`_tools/tmp-s47/qwin-dhcp3/ser.txt`):

```
up rtl8169: /bin/service up /service/rtl8169 -label rtl8169_0 -args instance=0 -period 5HZ
driver rtl8169: exit=0
service(rtl8169) disse:
comando: /bin/service up /service/rtl8169 ... exit=0
DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
DRIVER-FALHOU driver=rtl8169 (DL_CONF nao fechou)
up e1000: /bin/service up /service/e1000 -label e1000_0 -args instance=0 -period 5HZ
driver e1000: exit=0
DL_CONF: hostaddr respondeu (52:54:00:12:34:56)
driver=e1000 VALIDADO (DL_CONF ok)
/dev/eth0: Broadcast DHCP DISCOVER   (x3)
sem endereco utilizavel; nao anunciar rede ativa
```

- o netinit do S47 valida o e1000 **sem `-c`** e com `-period 5HZ`; o rtl8169
  (sem placa no QEMU) e' rejeitado como deve;
- `_tools/tmp-s47-pcap.py` no `net.pcap` desse ensaio: 3 DISCOVER
  (`0.0.0.0:68 -> 255.255.255.255:67`, xid `2bf5ff00`, chaddr
  `52:54:00:12:34:56`) e 3 **OFFER** (`10.0.2.2:67 -> 255.255.255.255:68`,
  yiaddr `10.0.2.15`) com **IP e UDP checksums validos** (`ok=True
  ip_ok=True`): o `ether2udp()` do dhcpd (`net/inet/ethernet/ether.c`:
  `eh_proto`, `ih_vers_ihl`, `ih_proto`, `oneC_sum(...) == ~0`,
  `udp_cksum(...) == ~0`) aceitaria o pacote;
- `_tools/tmp-s47-dhcp-direct.py` (driver + inet.conf + inet + hostaddr +
  `dhcpd -d1`, **sem netinit**; `_tools/tmp-s47/qwin-direct/ser.txt`):
  `service e1000 exit=0`, `service inet exit=0`, `hostaddr exit=0`,
  3 DISCOVER e **o mesmo silencio** -- o polling do `ifconfig -I /dev/ip0`
  do netinit **nao e' a causa**;
- **em aberto**: o RX do e1000/onet neste QEMU.  No S44AG o DHCP fechou
  neste mesmo driver/kernel (`ARP who-has 10.0.2.15` + ICMP router
  solicitation no pcap), mas o ensaio S44AG correu no QEMU do **WSL** com
  `-smp 4` (`_tools/tmp-qemu-s44.sh`); os ensaios S46/S47 correm no QEMU
  11.1 do **Windows** com `-smp 1` (com `-smp 4` o Windows QEMU fica no VBE).
  Suspeito: a entrega das interrupcoes do e1000 com `-smp 1` neste QEMU
  (leitura do `PCI_ILR` / IOAPIC) -- no HP real o problema e' outro (12.1).
- o `ping` **nao existe** nesta imagem (`/usr/bin/ping: not found`), logo nao
  serve para provar o RX; a imagem tem `arp`, `udpstat`, `host`, `fetch`.

### 12.5 Entregavel (S47)

- `etc/girotron-netinit` (**30 885 B**, sha
  `38a7b85e8f281b456c776f2a251b99c47285ca872fc892c0109f220acc3df136`) na imagem
  `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `f5025c7406f879bcc95c93e74f71409fe1117bae279b5e180305b5baececa42a`
  (396 361 728 B); backup da anterior (S46, `983589c3...`) em
  `.img.s47-bak`; script `_tools/tmp-s47-netinit-img.py`;
- `Verify-GiroTron-Final-Image.sh <imagem entregavel>` -> `VERIFICACAO: OK`
  (sem argumento o script usa a imagem antiga `girotron-15b-escrita-hdc-...`
  e falha por isso, nao pela imagem);
- testes (WSL): `test_girotron_netinit` + `test_girotron_net_pci` +
  `test_girotron_blindagem_usb` = **27 OK** (novo:
  `test_driver_up_logs_the_service_output_and_survives_a_timeout`; o
  `test_no_procfs_mount_and_short_timeouts` passou a exigir o `up` sem `-c`,
  com `-period 5HZ` e o tecto de 12 s);
- codigo MINIX lido nesta volta (copias em `_tools/tmp-s46/`):
  `rs-request.c` (`do_up`, `check_request`), `rs-manager-real.c`
  (`publish_service`, `edit_slot`, `init_slot`, `create_service`,
  `alloc_slot`, `read_exec`), `rs-const.h`, `rs-exec.c`, `rs-main.c`,
  `rs-table.c`, `svc-parse.c` / `svc-parse.orig.c`;


## 13. S48 (2026-12-24): o `exit()` dos drivers de rede que o kernel NEGA
##     (`for(;;)` em `sef_exit`), o canal `/var/log/messages` e o BAR do 8168

### 13.1 A descoberta: `SYSTEM: denied request 53 from 163952`

No ensaio S48 (imagem de diagnostico `_tools/tmp-s48-netdiag.py`, QEMU do
Windows `-smp 1`, NIC e1000, `_tools/tmp-s48/qwin-diag/ser.txt`) o
`/var/log/messages` mostrou, 3 s depois do DL_CONF do e1000:

```
Dec 24 15:47:29 minix kernel: e1000#0: Intel PRO/1000 MT Desktop Adapter (8086/100e/00) at 0.2.0
Dec 24 15:47:32 minix kernel: SYSTEM: denied request 53 from 163952.
```

1. **o `printf` dos drivers chega ao `/var/log/messages`** (a etiqueta e'
   "minix kernel"): e' o canal que faltava para "ver" o rtl8169 no HP;
2. **pedido 53 = `SYS_EXIT`** (`KERNEL_CALL + 53`, `include/minix/com.h`) --
   o `kernel/system.c: kernel_call_dispatch()` recusou porque o bit nao esta'
   na mascara do processo (`priv(caller)->s_k_call_mask`).

Quem chama `sys_exit()`: **`libsys/sef.c: sef_exit()`**, que e' o `_exit` dos
servicos SEF (`__weak_alias(_exit, sef_exit)`).  E o `sef_exit()` faz:

```c
  sys_exit();
  printf("Warning: system service %d couldn't exit\n", sef_self_endpoint);
  for(;;) { }
```

Ou seja: um driver de rede que recebe **SIGTERM** (o `service down` do RS:
`servers/rs/manager.c: stop_service()` -> `sys_kill(ep, SIGTERM)`) entra no
seu `sef_cb_signal_handler()` -> `exit()` -> `sys_exit()` **NEGADO** ->
**fica em `for(;;) {}` a queimar CPU na prioridade do driver**.  O RS so' o
mata depois: `servers/rs/request.c` (`r_stop_tm > 2*RS_DELTA_T` ->
`crash_service()` -> `SIGKILL`; o PM mata com `srv_kill(..., ksig=TRUE)`).

Quem pode ou nao chamar `sys_exit` (apurado no S49, ver §14):

- o `system` de um servico nao e' so' a lista do `.conf`: o RS junta-lhe as
  **basic calls** (`servers/rs/manager.c: edit_slot` ->
  `fill_call_mask(basic_kc, ...)` quando `RSS_SYS_BASIC_CALLS` esta' posto,
  que e' o valor por omissao de `do_config`), e
  `include/minix/com.h: SYS_BASIC_CALLS` **inclui `SYS_EXIT`**.  Logo um
  servico normal (driver, inet, ...) **tem** `SYS_EXIT` -- o `system_tab[]`
  de `commands/service/parse.c` nao ter `EXIT` **nao** explica o
  `denied request 53` (era a hipotese inicial do S48, entretanto corrigida);
- os servicos do **boot image** (`servers/rs/table.c`: rs, vm, pm, sched,
  vfs, ds, tty, memory, fs_imgrd, pfs, init) tem a mascara do
  `boot_image_priv_table`: `calls = SRV_OR_USR(rp, ALL_C, NO_C)` -- todos
  tem `ALL_C` menos **`init`** (`USR_F`, sem `SYS_PROC` -> `no_c`, nenhum
  kernel call);
- **o que o S49 foi procurar**: quem, no caminho do netinit, tem uma mascara
  sem `SYS_EXIT` e la' chega (ver §14).

Consequencia pratica (explica a queixa "depois do rede o teclado e o rato
ficam instaveis"): **cada candidato que o netinit testa e derruba custa ~2 s
de sistema com um driver em busy-loop**, e no HP o netinit derruba 3-4
candidatos (`e1000`, `rtl8139`, `virtio_net` e o proprio `rtl8169`).

### 13.2 O que o S48 mudou no driver `rtl8169` (`_tools/tmp-s48-rtl8169-patch.py`)

Compilado no WSL com `/root/obj.i386-nonpae/nbmake-i386` (arvore non-PAE,
`phys_bytes` 32 bits; o `libsys.a` do link e' o mesmo do S44T:
sha `acd02a12...` em `/root/minix-src/obj/destdir.i386/usr/lib/libsys.a` =
`/root/obj.i386-nonpae/minix/lib/libsys/libsys.a`).

1. **diagnostico sempre activo** (o original tinha tudo em `#if VERBOSE` 0):
   `rl_probe` imprime `%s: %s %04x/%04x em %s bar0=0x... bar1=0x... irq=N`
   e `registos em I/O 0x...` ou `registos em MMIO 0x...` ou
   `vm_map_phys(...) falhou` / `sem BAR utilizavel`; `rl_reset_hw` imprime
   `TCR=... modelo=...` e o reset falhado passa a ter `\n` e o valor de
   `CR`; `rl_init_hw` imprime `MAC xx:xx:...`; `rl_init` imprime
   `DL_CONF recebido`, `sem placa (re_seen=0) -> DL_CONF ENXIO` e
   `init_hw concluido (mode=...)`.
2. **BAR0/BAR1 em I/O *ou* MMIO**: o original fazia
   `bar = pci_attr_r32(devind, PCI_BAR) & 0xffffffe0; if (bar < 0x400) panic()`
   -- assumia SEMPRE BAR0 de portas de I/O.  Num 8168 o BAR0 pode vir em
   memoria: agora BAR0 bit0=1 -> I/O (como antes); BAR0 != 0 -> MMIO
   (`vm_map_phys(SELF, base & ~0xfff, 0x1000)` + acesso por ponteiro);
   BAR0 == 0 -> tenta BAR1.  `port_t` passou a `u32_t` em todo o ficheiro
   (um BAR MMIO nao cabe em 16 bits); `mdio_write/read` tambem.
3. **SIGTERM sem `exit()`**: o handler so' reinicia a placa e volta (o SEF
   retoma o receive; o RS mata com SIGKILL) -- acaba o `for(;;)` de 13.1
   para este driver.

### 13.3 O que o S48 mudou no netinit (so' script)

- `mensagens_rede()`: `/usr/bin/tail -n 80 /var/log/messages | sed -n -e
  '/rtl8169/p' -e '/rtl8139/p' -e '/e1000/p' -e '/virtio/p' -e
  '/denied request/p' -e '/couldn.t exit/p' -e '/RS: /p' -e '/panic/p' |
  tail -n <n>`;
- `derrubar_driver`: o `service down <driver>_0` deixa de ir para
  `/dev/null` (`down_exit=$?`, linha `derrubar <drv>: service down <drv>_0
  exit=<n>`) e mostra as ultimas linhas de `mensagens_rede 5`;
- **`RESUMO:` no fim do log** (`RESUMO: rtl8169=nao(up=0) e1000=OK`) e as
  mensagens dos drivers no fim do log, tanto no ramo `SEM-DRIVER`/`SEM-IP`
  como depois do `VALIDADO` -- a sonda so' mostra os ultimos 1536 bytes do
  `girotron-net.log`, logo o veredicto tem de estar no FIM.

### 13.4 Entregavel (S48)

- `service/rtl8169` **70 966 B** (sha
  `1601541d2193b92ff5b3b7372b9bb08448d6d69b2c3696b03e47bae7f8809ada`) e
  `etc/girotron-netinit` **33 467 B** (sha
  `0688a28696a005ceee2c034db3fa39ca106abf5f3e9e7a2500d0937cae79d90e`) na
  imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `83d8586bac51b1691a43d1d1fab59198a4141f107c577c337672863fc35d571a`
  (396 361 728 B); backup da S47 (`f5025c74...`) em `.img.s48-bak`; script
  `_tools/tmp-s48-img.py`;
- `Verify-GiroTron-Final-Image.sh <imagem>` -> `VERIFICACAO: OK`;
- testes (WSL): 28 OK (novo:
  `test_s48_driver_messages_and_candidate_summary`).

### 13.5 Ensaio S48b no QEMU do Windows (`-smp 1`, NIC e1000, imagem de ensaio)

`_tools/tmp-s48/run-diag2.ps1` (QEMU directo, monitor tcp 5622, fica ate'
aparecer `===== S48 FIM =====` no serial; saida em
`_tools/tmp-s48/qwin-diag2b/ser.txt`).  O log do netinit passou a mostrar,
pela primeira vez, o que o driver disse:

```
a testar /service/rtl8169
up rtl8169: .../service up /service/rtl8169 -label rtl8169_0 -args instance=0 -period 5HZ
driver rtl8169: exit=0
driver=rtl8169 anunciou-se (exit=0)
DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
DRIVER-FALHOU driver=rtl8169 (DL_CONF nao fechou)
derrubar rtl8169: service down rtl8169_0 exit=0
mensagens depois de derrubar rtl8169:
Dec 24 17:53:33 minix kernel: rtl8169: DL_CONF recebido
Dec 24 17:53:33 minix kernel: rtl8169#0: sem placa (re_seen=0) -> DL_CONF ENXIO
Dec 24 17:53:50 minix kernel: SYSTEM: denied request 53 from 163905.
a testar /service/e1000
...
DL_CONF: hostaddr respondeu (52:54:00:12:34:56)
driver=e1000 VALIDADO (DL_CONF ok)
RESUMO: rtl8169=nao(up=0) e1000=OK
...
RESUMO: rtl8169=nao(up=0) e1000=OK
mensagens dos drivers (via /var/log/messages):
Dec 24 17:53:58 minix kernel: e1000#0: Intel PRO/1000 MT Desktop Adapter (8086/100e/00) at 0.2.0
```

- o **diagnostico novo funciona**: `DL_CONF recebido` + `sem placa
  (re_seen=0) -> DL_CONF ENXIO` chegam ao log do netinit via
  `/var/log/messages` (no QEMU nao ha Realtek, logo o `rl_probe` sai antes do
  `printf` do BAR -- `pci_first_dev` devolve 0; no HP, se a placa for
  encontrada, aparecem as linhas `rtl8169#0: <nome> 10ec/8168 em ... bar0=...
  bar1=... irq=...` e `registos em I/O|MMIO`);
- o `derrubar rtl8169: service down rtl8169_0 exit=0` aparece no log;
- `RESUMO: rtl8169=nao(up=0) e1000=OK` sai duas vezes (VALIDADO e SEM-IP);
- **o `denied request 53` continua a aparecer UMA vez, 2 s depois do
  `derrubar rtl8169` e de OUTRO processo (slot 65; no ensaio anterior era o
  slot 112)**: o `rtl8169` novo ja' nao chama `exit()` (o handler de SIGTERM
  so' reinicia a placa), logo **ha' outro servico SEF no caminho do netinit
  que ainda cai no `sef_exit()`**.  Nao ficou identificado; o que se sabe:
  - o `/etc/system.conf` do MINIX tem `service inet { uid 0; };` -- **sem
    `system` nenhum** (nenhum kernel call permitido) -- e o `inet` e' um
    servico SEF (`net/inet/inet.c`: `sef_startup`/`sef_receive_status`), mas
    **nao** define `sef_setcb_signal_handler`: o handler por omissao e'
    `sef_cb_signal_handler_null` (ignora o SIGTERM) -> o RS mata-o por
    SIGKILL 2 s depois (`r_stop_tm`) -> **nao** passa por `sef_exit()`;
  - os unicos chamadores de `sys_exit()` na arvore sao `libsys/sef.c:
    sef_exit()` (`grep sys_exit` em `servers/`+`drivers/`: zero);
  - o `inet` so' tem um `exit(1)` alcancavel (`inet.c:207`, se o
    `gettimeofday` falhar no init) -- se fosse esse, o inet ficava preso em
    `for(;;)` e o DL_CONF nao fecharia (e fechou);
  - **teste barato para o S49**: num ensaio, fazer `service down inet`
    sozinho e `service down <driver>_0` sozinho, com `mensagens_rede` depois
    de cada um (e' o que o `derrubar_driver` passou a mostrar).
- `devmand` ficou `EXECUTANDO pid=62` antes e depois (o netinit nao lhe toca);
- o DHCP continua igual (3 DISCOVER, sem OFFER aceite) -- em aberto (12.4);
- **proximo passo (S49)**: dar `EXIT` aos servicos que ainda o pedem -- exige
  `{ "EXIT", SYS_EXIT }` no `system_tab[]` de `commands/service/parse.c`
  (reconstruir `/bin/service`) e `system EXIT;` nos .conf (inet e os 3
  drivers que ainda chamam `exit()` no stop: e1000, rtl8139, virtio_net).
  Assim o `exit()` passa a funcionar e o `for(;;)` desaparece de vez.
  **(CORRIGIDO no S49: ver §14.1 -- esta hipotese estava ERRADA.)**


## 14. S49 (2026-12-24): a hipotese do `EXIT` caiu, o ensaio passo-a-passo, e
##     o `RCTL.BAM` do e1000 (o OFFER do DHCP que o dhcpd nunca via)

### 14.1 A hipotese do `EXIT` no `parse.c` estava errada

Lido no S49 (`include/minix/com.h`, `servers/rs/manager.c`,
`servers/rs/table.c`, `servers/rs/utility.c`):

- `SYS_BASIC_CALLS` **inclui `SYS_EXIT`**:
  `SYS_EXIT, SYS_SAFECOPYFROM, SYS_SAFECOPYTO, SYS_VSAFECOPY, SYS_GETINFO,
  SYS_TIMES, SYS_SETALARM, SYS_SETGRANT, SYS_PROFBUF, SYS_DIAGCTL,
  SYS_STATECTL, SYS_SAFEMEMSET, SYS_AI`;
- `do_config` (`commands/service/parse.c`) poe `RSS_VM_BASIC_CALLS |
  RSS_SYS_BASIC_CALLS` por omissao e uma lista `system UMAP IRQCTL DEVIO`
  **nao** tira as basic calls (so' `system NONE` o faz);
- `rs/manager.c: edit_slot` (o caminho de `init_slot`, usado no `service up`)
  faz `fill_call_mask(basic_kc, NR_SYS_CALLS, mask, KERNEL_CALL, FALSE)` com
  `basic_kc[] = { SYS_BASIC_CALLS, NULL_C }` -> o bit 53 fica ligado;
- os servicos do boot image (`rs/table.c: boot_image_priv_table`) tem
  `calls = SRV_OR_USR(rp, ALL_C, NO_C)`: todos `ALL_C` menos **`init`**
  (`USR_F`, sem `SYS_PROC` -> `no_c`).

Ou seja: `system_tab[]` nao ter `EXIT` e' um buraco cosmetico do upstream (um
`system EXIT;` no .conf nao fazia nada), mas **nao** explica o
`denied request 53`.  Os scripts `_tools/tmp-s49-service-exit-patch.py` e
`_tools/tmp-s49-conf.py` (reconstroem o `/bin/service` e os .conf) foram
feitos e **postos de parte**: a imagem entregavel **nao** os leva.

### 14.2 Ensaio passo-a-passo (`_tools/tmp-s49-netdiag.py`, `_tools/tmp-s49/run-diag3.ps1`)

`etc/s49-diag` (novo ficheiro na RAM-root) corre depois do desktop (+60 s):
netinit normal e depois, por ordem, com `tail -n 8 /var/log/messages` entre
cada passo (`_tools/tmp-s49/qwin-diag3/ser.txt`):

```
--- 1. service down inet ---
Request 0x701 to RS failed: No such process (error 3)      (o netinit no
                                                             SEM-IP ja' o tinha derrubado)
--- 2. service up rtl8169 (s49rtl_0) ---   up s49rtl rc=0
--- 3. service down s49rtl_0 ---           down s49rtl rc=0
    messages apos down s49rtl:  ... so' "USB transfer failed"/"USBD:" ...
--- 4. service down e1000_0 ---            rc=3 (ja' derrubado pelo netinit)
--- 5. dhcpd -d2 durante 12 s ---
    Memory use = 21476 / Nothing more to do! Starting over...   (x6)
```

1. **`service down rtl8169_0` ja' NAO gera `denied request 53`** -- o
   handler de SIGTERM do rtl8169 do S48 (que voltou a chamar `exit()`)
   resolveu esse lado;
2. `down inet`/`down e1000_0` aqui dao rc=3 (ESRCH) porque o ramo `SEM-IP` do
   netinit ja' tinha derrubado os dois (`bounded 2 service down inet` +
   `service down ${net_driver}_0`) -- o ensaio nao chega a exercitar o
   `down inet` com o inet vivo;
3. **o `dhcpd -d2` nao recebe pacote NENHUM** (o `-d2` imprime `printdhcp`
   quando chega um DHCP; so' apareceu `Nothing more to do! Starting over...`);
4. o `/var/log/messages` deste ensaio esta' poluido por
   `USB transfer failed` / `USBD: URB non-control transfer, failed` (o
   `usb_mouse` do QEMU falha transferencias ~1/s); foi por isso que o
   `tail -n 40` do passo 0 nao mostrou as linhas do netinit.

Fica em aberto **um** `denied request 53` por netinit, que so' aparece no
`derrubar_driver` (com o inet vivo): o unico SEF que ainda pode chama'-lo e'
o `inet`, mas o `inet` nao tem handler de SIGTERM
(`sef_cb_signal_handler_null` -> ignora; o RS mata-o por SIGKILL 2 s depois
e o PM faz `sig_proc_exit`), e o PM nao chama `sys_exit` em lado nenhum
(`grep sys_exit servers/ drivers/`: zero) -- **atribuicao continua em
aberto**, numa ocorrencia de 2 s por netinit (nao afecta o resultado).

### 14.3 O OFFER do DHCP: o `e1000` nunca ligava `RCTL.BAM` (aceitar broadcast)

O `e1000.c` so' fazia `e1000_reg_set(e, E1000_REG_RCTL, E1000_REG_RCTL_MPE)`
(multicast) na configuracao do hardware; **`E1000_REG_RCTL_BAM` (bit 15 =
aceitar broadcast) esta' definido em `e1000_reg.h` mas nunca era ligado**.
O DHCP responde ao DISCOVER com um **broadcast** (`255.255.255.255:68`): sem
BAM a placa (e o modelo `e1000` do QEMU) filtra-o antes do anel de RX -- o
pcap mostra os 3 OFFER com checksums validos (o `filter-dump` do QEMU le'
antes do filtro da placa) e o dhcpd nunca os ve' (§12.4, §14.2).

Os drivers Realtek **ligam** `RL_RCR_AB` (`rtl8169.c:1226-1234` em
`rl_rec_mode`, `rtl8139.c:753-763`) -- e' por isso que o mesmo kernel/dhcpd
fechou o DHCP no S44AG (QEMU com rtl8139) e nao fecha com o e1000.

Correcao (`_tools/tmp-s49-e1000-bam-patch.py`, marca GT-S49, idempotente):

```c
    e1000_reg_set(e,   E1000_REG_RCTL,  E1000_REG_RCTL_MPE |
                    E1000_REG_RCTL_BAM);
```

`service/e1000` reconstruido no WSL non-PAE: **62 300 B**, sha
`f8698596a3fec60f2d909e341ddca385eef731155c5899f8b851e41b68c1c679`.

**O rtl8169 (o do HP) ja' aceita broadcast** -- esta correcao nao muda nada
no HP; serve para o laboratorio (e1000) passar a fechar o DHCP.

### 14.4 Entregavel (S49)

- `service/e1000` **62 300 B** (sha `f8698596...`) na imagem
  `_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
  `8f59b0b244dbf18662bb059468fde19559bc1d037fb53490c47d165b15af8cc5`
  (396 361 728 B); backup da S48 (`83d8586b...`) em `.img.s49-bak`; script
  `_tools/tmp-s49-img.py`; `Verify-GiroTron-Final-Image.sh <img>` ->
  `VERIFICACAO: OK`;
- o resto da imagem e' igual ao S48 (netinit 33 467 B, rtl8169 70 966 B);
- ensaio de validacao do BAM: ver §14.5.

### 14.5 Ensaio S49b (QEMU do Windows, `-smp 1`, NIC e1000): o DHCP FECHOU

Imagem de ensaio refeita com `_tools/tmp-s48-netdiag.py` a partir da
entregavel S49 (e1000 com BAM); QEMU com `_tools/tmp-s48/run-diag2.ps1`
(`-OutDir _tools/tmp-s49/qwin-diag4 -Port 5624`, serial em
`_tools/tmp-s49/qwin-diag4/ser.txt`).  Log do netinit:

```
driver rtl8169: exit=0
DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
DRIVER-FALHOU driver=rtl8169 (DL_CONF nao fechou)
derrubar rtl8169: service down rtl8169_0 exit=0
mensagens depois de derrubar rtl8169:
Dec 24 20:48:43 minix kernel: rtl8169: DL_CONF recebido
Dec 24 20:48:43 minix kernel: rtl8169#0: sem placa (re_seen=0) -> DL_CONF ENXIO
Dec 24 20:48:55 minix kernel: SYSTEM: denied request 53 from 163896.
a testar /service/e1000
...
DL_CONF: hostaddr respondeu (52:54:00:12:34:56)
driver=e1000 VALIDADO (DL_CONF ok)
RESUMO: rtl8169=nao(up=0) e1000=OK
dhcpd lancado (pid 1074, -d1)
/dev/eth0: Ethernet address is 52:54:00:12:34:56
/dev/eth0: Broadcast DHCP DISCOVER
/dev/eth0: Got a DHCP OFFER from 10.0.2.2
/dev/eth0: Broadcast DHCP REQUEST
/dev/eth0: Got a DHCP ACK from 10.0.2.2
/dev/ip0: Address set to 10.0.2.15/24
estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao
```

1. **o `RCTL.BAM` era mesmo a causa do OFFER que o dhcpd nunca via**: com o
   e1000 reconstruido o DHCP fecha em ~1 s (`DISCOVER` -> `OFFER` ->
   `REQUEST` -> `ACK` -> `Address set to 10.0.2.15/24`) e o netinit chega a
   `CONFIGURADO driver=e1000 ip=10.0.2.15` (o `internet=nao` e' so' a prova
   de conectividade: `ping` nao existe nesta imagem);
2. o `denied request 53` (1 por netinit, slot 56/65/112 conforme o arranque)
   **nao** vem de um `service down`: neste ensaio aconteceu **12 s depois do
   ENXIO do rtl8169, ainda DENTRO da janela do `hostaddr`**, antes de qualquer
   `derrubar_driver` (os downs so' acontecem depois de o `dl_conf_probe`
   estourar os 15 s).  Ou seja: e' o proprio `inet` (ou um servico dele) a
   reagir ao `DL_CONF` falhado do rtl8169 -- **fica em aberto** (1 ocorrencia,
   2 s, nao muda o resultado); para o apanhar seria preciso instrumentar o
   `inet` (ex.: `-DPANIC ...`/printf no `eth_restart`) ou correr
   `service down` isolado com o inet vivo;
3. o resto do S48 mantem-se: `rtl8169` rejeitado sem placa (ENXIO), `e1000`
   validado, `RESUMO:` no fim do log, `devmand EXECUTANDO pid=62`.



## 15. S50 (2026-12-24): a sonda do HP com o S49 -- o `inet` que nao subia
##     (`stat` -> EINVAL do VFS), o `bounded` sem status e os drivers de rede
##     que ainda chamavam `exit()` no SIGTERM

### 15.1 As duas sondas do operador (a mesma sessao, antes e depois do `rede`)

`x:/sonda.md` (18:44:53, antes do `rede`) e `x:/sonda-1.md` (18:46:41, 46 s
depois):

| | antes (`sonda.md`) | depois (`sonda-1.md`) |
|---|---|---|
| `net` | `off` (a pedido) | `A-LIGAR driver virtio_net (4/4)` (ha 46 s) |
| `devmand` | `EXECUTANDO pid=62` | **fora do `procs`** (morreu 18:45:35) |
| ecra | `vigia: loop_max=266 draw_max=50 loop_lentas=0` | `loop_max=3066 draw_max=450 loop_lentas=6` |
| `/var/log/messages` | -- | 5 x `SYSTEM: denied request 53` (18:41:43 .. 18:45:05) |

O `girotron-net.log` inteiro tem 3451 B; a sonda mostra os ultimos 1536 B
(comeca a meio de uma linha):

```
bar e1000: service down e1000_0 exit=124
mensagens depois de derrubar e1000:
Dec 24 18:41:43 minix kernel: SYSTEM: denied request 53 from 98541.
Dec 24 18:43:59 minix kernel: SYSTEM: denied request 53 from 131174.
Dec 24 18:44:35 minix kernel: SYSTEM: denied request 53 from 131190.
Dec 24 18:44:59 minix kernel: SYSTEM: denied request 53 from 131193.
Dec 24 18:45:05 minix kernel: SYSTEM: denied request 53 from 131209.
a testar /service/rtl8139
up rtl8139: /bin/service up /service/rtl8139 -label rtl8139_0 -args instance=0 -period 5HZ
driver rtl8139: exit=0
service(rtl8139) disse:
comando: /bin/service up /service/rtl8139 -label rtl8139_0 -args instance=0 -period 5HZ exit=0
driver=rtl8139 anunciou-se (exit=0)
inet.conf: eth0 rtl8139 0 { default; };
/service/inet: Invalid argument
/bin/service: couldn't get stat binary
/etc/girotron-netinit: cannot create /tmp/girotron-bounded.864: error 22
comando: /bin/service -c up /service/inet -dev /dev/ip tempo esgotado (8s); a seguir
INET-FALHOU: o inet nao subiu com rtl8139
DRIVER-FALHOU driver=rtl8139 (DL_CONF nao fechou)
derrubar rtl8139: service down rtl8139_0 exit=0
mensagens depois de derrubar rtl8139:
... (as mesmas 5 linhas)
a testar /service/virtio_net
```

O inicio (1915 B que a sonda nao mostra) reconstroi-se pelo tamanho e pelas
linhas que o script escreve: o `rtl8169` e o `e1000` tambem falharam no
`inet` (8 s de tecto em cada) e os `up` dos dois deram 124 (12 s).

### 15.2 O que se apurou no codigo

1. **`service` nao conseguia fazer `stat("/service/inet")`**:
   `commands/service/service.c:270` (`stat(req_path, &stat_buf)`) -> `perror`
   ("/service/inet: Invalid argument") -> "couldn't get stat binary" ->
   `exit(22)`.  O VFS devolve **EINVAL** por `servers/vfs/utility.c:78-82`
   (`fetch_name`): qualquer falha do `sys_datacopy_wrapper()` (copiar o
   caminho do chamador para o VFS) vira `err_code = EINVAL`.  O wrapper
   (`utility.c:171-212`) falha quando a 1.a copia da' EFAULT (a pagina do
   chamador nao esta' presente) e o pedido ao VM
   (`vm_vfs_procctl_handlemem` -> `servers/vm/exit.c: VMPPARAM_HANDLEMEM` ->
   `pagefaults.c: handle_memory_step`) nao a resolve (`map_lookup` NULL ->
   EFAULT, `map_pf` ENOMEM, `do_procctl` EINVAL com endpoint invalido).
   **E' o sistema, nao o driver** -- e o `EINVAL` e' um "nao consegui copiar o
   caminho", nao um argumento errado.
2. **o mesmo EINVAL apanhou o subshell do `bounded`**:
   `cannot create /tmp/girotron-bounded.864: error 22` (o `echo "$?" >
   "$bounded_status"` do subshell).  Sem status, o `bounded` ficava os 8 s do
   tecto e no fim mandava `SIGKILL` a um pid que ja' nao existia.
3. **consequencia**: o `dl_conf_probe` NUNCA corria (o `inet_apontar` falhava
   antes) e o log dizia `DRIVER-FALHOU driver=<cand> (DL_CONF nao fechou)` --
   o driver nao teve culpa.  O netinit gastou os 4 candidatos e ficou preso em
   `A-LIGAR driver virtio_net (4/4)` (foi por isso que a sonda o apanhou a
   meio).
4. **os outros drivers ainda chamavam `exit()` no SIGTERM**: `e1000.c:166`
   (`sef_cb_signal_handler` -> `e1000_stop` -> `exit(EXIT_SUCCESS)`),
   `rtl8139.c:247` (`exit(0)`), `virtio_net.c:679` (`exit(1)`).  O S48 so'
   tinha corrigido o `rtl8169`.  No HP o netinit sobe e derruba `e1000`,
   `rtl8139` e `virtio_net`: cada derrube = `SYSTEM: denied request 53` +
   `for(;;)` ~2 s na prioridade do driver -> e' o `loop_max_ms=3066` e os
   `loop_lentas=6` da sonda-1 (a queixa "depois do rede o teclado e o rato
   ficam instaveis").
5. **o `devmand` morreu as 18:45:35** (`devmand error: could not open event
   file /sys/events bailing out`; o `sh` que ele lanca diz `Cannot determine
   current working directory` = o `stat(".")` do `__getcwd` a receber o mesmo
   EINVAL, e `cannot create /var/run/girotron-devmand.status.tmp.58: error
   22`); o `procs` da sonda-1 ja' nao o tem -> os dispositivos USB (teclado e
   rato USB) ficam sem gestor.

### 15.3 Correcoes (S50)

**Drivers** (`_tools/tmp-s50-drivers-patch.py`, marca GT-S50, WSL non-PAE,
`/root/obj.i386-nonpae/nbmake-i386`; o `libsys.a` do link continua o do S44T,
sha `acd02a12...`): SIGTERM sem `exit()` em `e1000` (`e1000_stop`), `rtl8139`
e `virtio_net` -- igual ao `rtl8169` do S48.  O handler so' reinicia/para a
placa e volta; o RS mata com SIGKILL.

| ficheiro | antes | agora |
|---|---|---|
| `service/e1000` | 62 300 B `f8698596...` (S49, com BAM) | 62 300 B `b18d7743...` |
| `service/rtl8139` | 68 412 B `a47e6f35...` | 68 348 B `b274512b...` |
| `service/virtio_net` | 66 826 B `d01f767d...` | 66 794 B `167af229...` |

**netinit** (`_tools/tmp-s50-netinit-patch.py`, so' o script;
`etc/girotron-netinit` 36 846 B sha `4324de91...`):

- `inet_apontar`: `bounded 8 /bin/service up /service/inet -dev /dev/ip`
  **sem `-c`** (RSS_COPY: com `-c` o RS lia os 464 KB do `inet` pelo VFS, o
  servidor unico -- o `/etc/usr/rc` do MINIX tambem nao usa `-c`:
  `up inet -script /etc/rs.inet -dev /dev/ip`), com ate' **3 tentativas** de
  1 s (`INET-TENTATIVA n/3 falhou (exit=N) com <drv>`); 0 ou 16 (EBUSY, ja'
  esta' a correr) = sucesso; `inet ativo com <drv> (tentativa N)`;
- `bounded`: `kill -0` no filho dentro do laco -> se o filho morreu sem
  escrever o status sai logo com **125** (`comando: ... terminou sem status
  (VFS EINVAL?); sem esperar o tecto`) em vez de esperar os `limit` s; o 125
  nao dispara a 2.a tentativa com `-c`;
- `tentar_candidato` + `candidato_com_repeticao`: o veredicto passou de
  `nao(up=N)` para **`nao(<passo>=<exit>)`** com passo `up`, `inet` ou `dl`;
  um falhanco no `inet` repete o **mesmo** candidato uma vez
  (`candidato <cand>: o inet falhou (tentativa 1/2); repetir`), em vez de o
  descartar e passar ao seguinte (no HP o `inet` falhou nos tres).

**Testes** (`_tools/tests/test_girotron_netinit.py`, 3 novos:
`test_s50_inet_without_c_and_with_retries`,
`test_s50_verdict_names_the_failed_step`,
`test_s50_bounded_does_not_wait_for_the_ceiling_when_child_died`; os contratos
antigos ajustados: `-c up /service/inet`, `try_driver "$drv"` e
`resumo ... nao(up=...)` deixaram de existir): **31 OK** no WSL
(`test_girotron_netinit` + `test_girotron_net_pci` + `test_girotron_blindagem_usb`).

### 15.4 Entregavel (S50)

- imagem `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
  (396 361 728 B) sha256
  `6d660e025827060b1f20aa7232e5f8eb1eb83a30a549594f79e192197fd6dd72`
  (backup `.img.s50-bak` = `8f59b0b2...` do S49);
- rebuild `_tools/tmp-s50-img.py`; `Verify-GiroTron-Final-Image.sh <img>` ->
  `VERIFICACAO: OK`; os `*.mfs` temporarios de `_tools/tmp-s50` apagados.

### 15.5 Ensaio S50 (QEMU do Windows, `-smp 1`, NIC e1000)

Imagem de ensaio refeita com `_tools/tmp-s48-netdiag.py` a partir da
entregavel S50; QEMU com `_tools/tmp-s50/run-qemu.ps1` (`-OutDir
_tools/tmp-s50/qwin-s50 -Port 5625`), serial em
`_tools/tmp-s50/qwin-s50/ser.txt`.  Log do netinit:

```
a testar /service/rtl8169
up rtl8169: /bin/service up /service/rtl8169 -label rtl8169_0 -args instance=0 -period 5HZ
driver rtl8169: exit=0
inet.conf: eth0 rtl8169 0 { default; };
comando: /bin/service up /service/inet -dev /dev/ip exit=0
inet ativo com rtl8169 (tentativa 1)
DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
DRIVER-FALHOU driver=rtl8169 (dl falhou, exit=0)
derrubar rtl8169: service down rtl8169_0 exit=124
mensagens depois de derrubar rtl8169:
  rtl8169: DL_CONF recebido
  rtl8169#0: sem placa (re_seen=0) -> DL_CONF ENXIO
  SYSTEM: denied request 53 from 163887.
a testar /service/e1000
...
comando: /bin/service up /service/inet -dev /dev/ip exit=0
inet ativo com e1000 (tentativa 1)
DL_CONF: hostaddr respondeu (52:54:00:12:34:56)
driver=e1000 VALIDADO (DL_CONF ok)
RESUMO: rtl8169=nao(dl=0) e1000=OK
dhcpd lancado (pid 1073, -d1)
/dev/eth0: Got a DHCP OFFER from 10.0.2.2
/dev/eth0: Got a DHCP ACK from 10.0.2.2
/dev/ip0: Address set to 10.0.2.15/24
estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao
```

1. o `inet` sobe **sem `-c`** e o netinit fecha o DHCP como antes (o
   `internet=nao` e' so' a prova de conectividade: `ping` nao existe);
2. o veredicto novo aparece: `rtl8169=nao(dl=0)` (passo `dl`) e
   `DRIVER-FALHOU driver=rtl8169 (dl falhou, exit=0)`;
3. o `denied request 53` que sobra (1 por netinit, 2 s) mantem-se e continua
   a nao ser dos drivers (o `rtl8169` desta imagem ja' nao chama `exit()`):
   aparece 12 s depois do `ENXIO`, dentro da janela do `hostaddr`;
4. `derrubar rtl8169: service down rtl8169_0 exit=124` (o RS nao respondeu em
   2 s) -- cosmetico: o `derrubar_driver` dos candidatos seguintes limpa.

### 15.6 Prova do retry (simulacao no WSL, `_tools/tmp-s50/gen-sim.py`)

O `inet_apontar` real, extraido do netinit, contra um `service` falso que
falha com `exit=22` ("/service/inet: Invalid argument" + "couldn't get stat
binary") nas duas primeiras chamadas:

```
comando: .../fake-service up /service/inet -dev /dev/ip exit=22
INET-TENTATIVA 1/3 falhou (exit=22) com e1000
comando: .../fake-service up /service/inet -dev /dev/ip exit=22
INET-TENTATIVA 2/3 falhou (exit=22) com e1000
comando: .../fake-service up /service/inet -dev /dev/ip exit=0
inet ativo com e1000 (tentativa 3)
RESULT=0   (e o marcador /var/run/girotron-inet.started e' criado)
```

Num arranque em que o `service` responde a' 1.a, o log fica
`inet ativo com e1000 (tentativa 1)` -- como no QEMU (15.5).

### 15.7 Em aberto

- **o EINVAL do VFS volta a aparecer?**  Nao se sabe por que e' que o
  `sys_datacopy_wrapper` falha no HP e nao no QEMU.  O netinit passou a
  sobreviver-lhe (3 tentativas, 2 voltas no mesmo candidato, sem esperar o
  tecto); um contador no VFS (`fetch_name`/`vm_vfs_procctl_handlemem`) diria
  se continua a acontecer, mas isso e' mexer no VFS -- fora do ambito.
- **`devmand` morto** (ponto 5 de 15.2): o mesmo EINVAL o derruba (o
  `/sys/events` nao abre).  Sem `devmand`, o teclado/rato USB ficam sem
  gestor.  Uma reposicao (`service up /service/devmand`) resolveria; nao foi
  feito (fora do ambito da rede).
- **o `denied request 53` por netinit** (1, 2 s, dentro do `hostaddr`):
  continua atribuido ao `inet` a reagir ao DL_CONF falhado; instrumentar o
  `inet` (`eth_restart`/`eth_check_driver`) e' o passo seguinte se incomodar.
- **HP**: gravar esta imagem e correr `rede`/`inet`; a sonda deve mostrar
  `inet ativo com rtl8169 (tentativa N)`, o `DL_CONF` a fechar (com as linhas
  do rtl8169: `bar0=... bar1=... irq=...`, `registos em I/O|MMIO`) e o estado
  `CONFIGURADO ...`; se o `inet` falhar as 3 tentativas, o log dira'
  `nao(inet=22)` -- e ja' nao culpa o driver.

## 16. S51 (2026-12-25) -- o `devmand` reposto no netinit e o `inet` sem
## `sef_exit` no SIGTERM

**Contexto**: os dois pontos que ficaram abertos no S50 (§15).

### 16.1 `devmand`: nao e' um `service` e ninguem o repunha

A sonda do HP (`x:/sonda-1.md`) mostra o `devmand` a morrer as 18:45:35 com
`could not open event file /sys/events` (o mesmo EINVAL do VFS que impede o
`inet` de subir, §15.2) e a desaparecer do `procs` -- o teclado/rato USB
ficam sem gestor.  No codigo: o `devmand` **nao** e' lancado por
`service up`; e' o `rc.local:1254` que faz `/bin/sh /etc/girotron-devmand-run
&`.  Esse supervisor (`girotron-devmand-run.sh`) faz `wait`, escreve
`/var/run/girotron-devmand.status` (`EXECUTANDO pid=N` / `TERMINOU pid=N
exit=N`) e **sai** -- quando o devmand morre, fica tudo parado.

**S51** (`_tools/tmp-s51-netinit-patch.py`, GT-S51; `etc/girotron-netinit`
38 992 B sha `611142f5...`): nova funcao `repor_devmand()` chamada antes do
1.o candidato de driver:

- le `/var/run/devmand.pid`; pid vivo -> `devmand vivo (pid=N); nada a repor`;
- pid morto + `/sys/events` legivel -> `/bin/sh /etc/girotron-devmand-run
  >/dev/null 2>&1 &`, espera ate' 4 s por pid vivo ->
  `devmand reposto (pid=N)` (e eco no serial);
- `/sys/events` ilegivel -> **nao tenta** (o devmand morreria no mesmo
  `open`): `... /sys/events ilegivel (EINVAL do VFS?); reposicao adiada`;
- ao fim de 4 s sem pid: `devmand NAO reposto (...)`.

Uma tentativa por `rede` (sem laco).  No laboratorio (S51, 25-12 13:04:55) o
log do netinit passou a ter `devmand vivo (pid=62); nada a repor`, como
esperado num sistema onde o devmand esta' de pe.

### 16.2 O `denied request 53` que sobra -- o `inet` e' SEF e o SIGTERM caia
### em `sef_exit`

`net/inet/inet.c` usa o SEF (`sef_local_startup`) e **nao** instalava handler
de sinal: o SIGTERM do `service down inet` (netinit, `derrubar_driver`)
batia no handler por omissao (`lib/libsys/sef_signal.c:
sef_cb_signal_handler_term` / `..._posix_default`), que chama
`sef_exit(1)` -> `sys_exit()` negado -> `for(;;) {}` ~2 s.

**S51** (`_tools/tmp-s51-inet-patch.py`, GT-S51):
`sef_setcb_signal_handler(inet_cb_signal_handler)` em `sef_local_startup`;
o handler so' registra (`inet: SIGTERM (GT-S51: sem sef_exit; o RS mata)`) e
volta; o RS manda SIGKILL ~2 s depois (`servers/rs/request.c: r_stop_tm >
2*RS_DELTA_T -> crash_service`).  `service/inet` 463 804 B sha
`7ddca08b...` (reconstruido no WSL: `/root/obj.i386-nonpae/nbmake-i386` em
`net/inet`, saida em `/root/obj.i386-nonpae/minix/net/inet/inet`).

### 16.3 Entregavel S51

Imagem sha256 `24497565a9c4776d2a397e652ce952bb0507dbbf1eb711f1a1077fc869a2a4e8`
(396 361 728 B; backup `.img.s51-bak` = `6d660e02...` do S50), rebuild
`_tools/tmp-s51-img.py`, `Verify-GiroTron-Final-Image.sh` = OK, **123 testes
OK** no WSL (4 novos do S51: 1 estrutural + 3 de comportamento do
`repor_devmand` em sandbox).

Laboratorio S51 (`_tools/tmp-48-netdiag.py` + `_tools/tmp-s50/run-qemu.ps1`,
serial em `_tools/tmp-s51/qwin-s51/ser.txt`): `devmand vivo (pid=62)` ->
rtl8169 (`dl falhou`) -> e1000 OK -> DHCP `CONFIGURADO driver=e1000
ip=10.0.2.15 internet=nao`.  **O `denied request 53` continuou**
(`from 163916`): nao era (so') o SIGTERM do inet.

Imagem de arranque (desktop): `_tools/tmp-s51/qwin-boot/shot.png`.

## 17. S52 (2026-12-25) -- tentativa (e recusa): `system EXIT;` nos .conf
## da rede + `/bin/service` com `EXIT` no `system_tab[]`

**Hipotese**: o `denied request 53` de cada `rede` vinha de um `exit()` /
`_exit()` / `panic()` de um servico SEF com a mascara sem o bit 53.

**O que se descobriu**: o S49 ja' tinha (a) acrescentado `{ "EXIT", SYS_EXIT }`
ao `system_tab[]` de `commands/service/parse.c` (GT-S49) e (b) gerado os
`.conf` com `system EXIT;` em `_tools/tmp-s49/` (`tmp-s49-conf.py`) -- mas
**nenhum dos dois entrou na imagem**: o `/etc/system.conf.d/rtl8169` do S51
ainda dizia `system UMAP IRQCTL DEVIO;` e o `/bin/service` da imagem nao
conhecia o nome.  O laboratorio S52 mostrou-o de forma inequivoca:

```
service: warning: do_system: ignoring unknown call 'EXIT' at
    /etc/system.conf.d/rtl8169:10
service: warning: do_system: ignoring unknown call 'EXIT' at
    /etc/system.conf:277
```

**Ensaio** (`_tools/tmp-s52-conf.py` + `_tools/tmp-s52-img.py`): imagem com
`bin/service` reconstruido (a77c447b...), `etc/system.conf` (`service inet`
com `system EXIT;`) e `EXIT` no `system` de rtl8169, e1000, rtl8139 e
virtio_net (imagem `d0dc0789...`).  Resultado no laboratorio
(`_tools/tmp-s52/qwin-s52b/ser.txt`): os avisos `ignoring unknown call
'EXIT'` desapareceram (o bit e' aceite) **e o `denied request 53` manteve-se**
(`from 163890`, no mesmo ponto: logo depois de `derrubar rtl8169`, que agora
faz `service down rtl8169_0 exit=124`).

**Conclusao**: nao e' (so') a mascara destes cinco servicos.  **Revertido**:
a imagem entregavel volta a ser a do S51 (`24497565...`; o backup
`.img.s52-bak` e' o S51).  Os scripts ficam para a proxima tentativa.

**O que fica assente sobre o 53**:
- 53 = `SYS_EXIT` (`include/minix/com.h`); o kernel nega em
  `kernel/system.c:112` quando o bit nao esta' em `s_k_call_mask`;
- o `exit()` de um servico SEF e' `sef_exit()` (`lib/libsys/sef.c:237`):
  `sys_exit()` + `for(;;) {}` + `Warning: system service N couldn't exit`;
- nao ha' `exit()` nos drivers de rede (GT-S48/S50) nem no SIGTERM do `inet`
  (GT-S51); a mascara destes servicos tem `EXIT` (S52); e sem `rede` nao ha'
  nenhum `denied` (arranque limpo, `_tools/tmp-s50/qwin-boot/ser.txt`);
- sobra: o processo viu-se por `p_nr` = 59 (163899, S52 v1), 50 (163890, S52
  v2), 76 (163916, S51), 47 (163887, S50) -- sempre ~12-16 s depois do
  `DL_CONF ENXIO` do rtl8169, dentro do `derrubar_driver()`;
- **proximo passo para o apanhar**: o procfs imprime o endpoint de cada
  processo (`fs/procfs/pid.c:99`, campo `p_endpoint`): no ensaio, montar
  procfs e ler `/proc/<pid>/psinfo` enquanto o `rede` corre, para casar
  `163890` com um nome (so' o kernel precisaria de mudar para o imprimir
  directamente em `kernel/system.c:112`).

## 18. S53 (2026-12-25) -- o kernel a dizer QUEM fez o `denied request 53`
## (preparado, BLOQUEADO: o kernel nao se constroi nesta arvore)

**Objectivo**: o `denied request 53` que sobra em cada `rede` so' traz o
endpoint (`from 163890`).  Uma linha em `kernel/system.c` (o `caller` esta' na
mao em `kernel_call_dispatch`) imprime o nome:

```c
printf("SYSTEM: denied request %d from %d (%s, p_nr %d).\n",
        call_nr, msg->m_source, caller->p_name, caller->p_nr);
```

**Escrito**: `_tools/tmp-s53-kernel-patch.py` (GT-S53; copia de seguranca
`kernel/system.c.orig-s53` na arvore `/root/minix-nonpae-fix-ps2`).  Nao vai
para a imagem entregavel -- so' para uma imagem de ensaio.

**BLOQUEIO (pre-existente, nada a ver com o patch)**: `nbmake-i386` em
`minix/kernel` **nao constroi** esta arvore:

- `arch/i386/arch_system.c: 'FPU_XSAVE_SIZE' undeclared` -- o sysroot
  (`/root/minix-src/obj/destdir.i386/usr/include/machine/fpu.h`, de 8 de
  Novembro) e' mais velho do que a arvore (o `fpu.h` da arvore tem o
  `FPU_XSAVE_SIZE`).  Contorna-se com `CPPFLAGS=-I/tmp/kinc` (`machine/fpu.h`
  copiado da arvore): o `arch_system.c` e o `system.c` (com o GT-S53)
  compilam;
- a seguir `system/do_sigsend.c: 'struct sigcontext' has no member named
  'sc_fpu_xsave_ext'` -- e o `sc_fpu_xsave_ext` **nao existe em header nenhum
  desta arvore** (`grep` em `minix/include` e no sysroot: nada).  A arvore
  non-PAE e' um mosaico: `do_sigsend.c`/`do_mcontext.c`/`do_sigreturn.c`
  esperam o suporte XSAVE que os headers nao tem.

Nao se foi mais longe: endireitar isto e' reinstalar headers/sincronizar a
arvore, nao e' uma linha.  O `kernel` do WSL (`obj.i386-nonpae`, 5 de Dez,
266 102 B; `strip` = 215 408 B) tambem **nao** e' o do ISO (215 320 B,
`01b6a9a6...`): o `.bss` e' 0x685d8 contra 0x7c5d8 -- o kernel da imagem veio
de um estado diferente da mesma linhagem, logo mesmo compilando seria preciso
validar o arranque.

**Alternativa que NAO toca no kernel** (fica proposta): o procfs imprime o
endpoint de cada processo no `psinfo` (`fs/procfs/pid.c:99`:
`"%d %c %d %s ..."` = versao, tipo, **endpoint**, **nome**, estado, ...).  No
ensaio: `service up /service/procfs` + `mount -t procfs none /proc` (o que o
netinit fazia antes de o considerar lento), um laco em fundo a copiar
`cat /proc/*/psinfo` para um ficheiro a cada segundo enquanto o `rede` corre,
e depois casar o endpoint do `denied` com o nome.

## 19. S53b-S53d (2026-12-25) -- o `denied request 53` medido: nao e' o `derrubar_driver`, nao e' o kill do `hostaddr`, aparece so' com o `inet` em limbo

Quatro ensaios em QEMU, todos com imagem derivada da S51 (a entregavel nao
mudou) e rc.local com um bloco de ensaio:

**S53 (`tmp-s53-procfsdiag.py`) -- o procfs nao serve.** `service -c up
/service/procfs` -> `Request 0x700 to RS failed: specified endpoint is not
alive (error 215)` (idem sem `-c`); o `mount -t procfs none /proc` diz
`mount: couldn't run /bin/service up /service/procfs -label 'fs_106_29f'` e
`Can't mount none on /proc: Unknown error 4294956800`. O `/service/procfs`
existe; morre logo porque o `main()` faz `if ((r = init_tree()) != OK) return
r;` (`fs/procfs/main.c`: VTreeFS/kernel incompativeis nesta imagem) e o RS
devolve 215. **O que o S53 deu de bom**: o `printf` do kernel CHEGA ao syslogd
-> `/var/log/messages` (`Dec 25 15:15:54 minix kernel: SYSTEM: denied request
53 from 163910.`).

**S53b (`tmp-s53-diag2.py`) -- cronologia.** netinit pela lista cega
(`if [ -r /proc/pci ]` -> `if false`), como no HP. Log: `rtl8169#0: sem placa
(re_seen=0) -> DL_CONF ENXIO` as 15:45:45, `denied 53` as 15:45:58,
`e1000 ... at 0.2.0` as 15:46:12. `devmand` (pid 62) continua vivo do
principio ao fim.

**S53c (`tmp-s53-diag3.py`) -- bisectio no `derrubar_driver()`.** Contagem de
`denied request 53` no `/var/log/messages`:

```
S53C antes de down inet:    16:07:22  1
S53C depois de down inet:   16:07:25  1
S53C depois de down rtl8169_0: 16:07:27  1
```

e a linha do kernel: `Dec 25 16:07:18 denied request 53 from 163911`. Ou seja
o `denied` **ja' tinha acontecido antes** de qualquer `service down`: nem o
`inet` nem o driver a serem desligados o provocam.

**S53d (`tmp-s53-diag4.py`) -- experiencia controlada, sem netinit nem kill.**
(1) so' `service up /service/rtl8169` -> 6 s -> `denied=0`. (2) `service up
/service/inet -dev /dev/ip` + `hostaddr -e -E /dev/eth0 &` **sem nunca o
matar** -> amostragem de 1 em 1 s: `denied` fica a 0 em t=1..11 e passa a 1 em
t=12 (~16:30:00, ~20 s depois do ENXIO das 16:29:39), com o `hostaddr` ainda
vivo (pendurado no `NWIOGETHSTAT`). Logo: **nao e' o `kill -KILL` do
`hostaddr`** (o tecto de 15 s do `dl_conf_probe` so' coincidia por tempo).

**Onde e' que um servico SEF chama `exit()` nesse estado** (unico `sys_exit()`
do sistema e' o do `lib/libsys/sef.c:245`, chamado por `sef_exit`, que e' o
`_exit` dos servicos SEF por `__weak_alias(_exit, sef_exit)`):

- `net/inet/generic/eth.c:1095`, dentro de `eth_restart_ioctl()`:
  `{ static int count; if (++count > 5) ip_panic(("too many restarts")); }`
  (`ip_panic` -> `panic` -> `lib/libsys/panic.c` -> `_exit(1)`);
- `net/inet/mnx_eth.c:306-311`, no fim do estado `OEPS_GETSTAT`:
  `assert(loc_port->etp_flags & EPF_GOT_ADDR); eth_restart_ioctl(loc_port);` --
  com o DL_CONF em ENXIO o `ep_osdep` fica em limbo
  (`mnx_eth.c:221-229`: `if (r < 0) { ip_warning(...); return; }` "Just leave
  it in limbo"), o `EPF_GOT_ADDR` nunca e' posto e o `assert`/o contador
  rebenta. E' o unico caminho que o S53d pode estar a percorrer: precisa de um
  cliente com `NWIOGETHSTAT` pendurado (o `hostaddr`).

**Porque e' que o kernel NEGA o `SYS_EXIT`** (e nao simplesmente o deixa
sair): `kernel/system.c:111` `GET_BIT(priv(caller)->s_k_call_mask, call_nr)`.
O `s_k_call_mask` vem de `rs_start->rss_system` + `RSS_SYS_BASIC_CALLS`
(`servers/rs/manager.c:1416-1421`, e `commands/service/parse.c:1089` poe
`RSS_VM_BASIC_CALLS|RSS_SYS_BASIC_CALLS` por omissao). O unico sitio que
**tira** as basic calls e' `system NONE;` (`parse.c:891`) e em todo o
`/etc/system.conf` da imagem so' **o `init`** o tem:

```
service init { uid 0; ipc pm vfs rs vm; system NONE; ... }
```

e `include/minix/priv.h:18`: `USER_PRIV_ID = static_priv_id(ROOT_USR_PROC_NR)`
com `ROOT_USR_PROC_NR = INIT_PROC_NR` (`com.h:73`) -- ou seja, o slot de
privilegios do `init` (mascara 0) e' o mesmo que o `do_fork.c:107` da' aos
filhos de processos privilegiados. Um servico SEF que fique com esse `priv`
(ou o proprio `init`) nao pode chamar `SYS_EXIT`: o `exit()` cai em
`sef_exit` -> `sys_exit` -> **negado (pedido 53)** -> `printf("Warning: system
service %d couldn't exit")` (que no `inet` vai para um stdout que nao e' o
log, por isso nunca apareceu em lado nenhum) -> `for(;;) {}` a queimar CPU ate'
ao SIGKILL do RS/`derrubar_driver`. Isto explica tambem porque o S52 (poer
`EXIT` no `system_tab[]` do `/bin/service`) nao mudou nada.

**Consequencia pratica**: o `denied 53` nao e' um sintoma de rede falhada a
mais -- e' o `inet` a bater no `panic`/`assert` do estado "DL_CONF em limbo
com um ioctl pendurado", e a mascara sem `EXIT` a transformar esse `exit()` num
ciclo infinito. O `netinit` (lado nosso) ja' tolera: mata o `inet` a seguir.

**Sitios para a correccao (S54, NAO aplicada -- mexe em codigo upstream do
`inet`, precisa de confirmacao)**: (a) `mnx_eth.c:310` so' chamar
`eth_restart_ioctl` quando `EPF_GOT_ADDR` estiver posto; (b) `eth.c:1095` sem
`ip_panic` (contador com tecto so' registado). (c) alternativa sem tocar no
`inet`: dar ao `inet` um `priv` proprio (entrada em system.conf) -- nao serve:
a mascara do `inet` ja' e' basic e o `denied` mostra que o `priv` que ele tem
nao e' o que o `service` pediu.

## 20. S54F (2026-12-25) -- o `SYSTEM: denied request 53` ACABOU: `service init` tinha `system NONE;` no `/etc/system.conf`

**Cadeia completa (tudo medido, ver sec. 19)**:

1. O `denied 53` (SYS_EXIT) nao e' do `netinit`, nem do `derrubar_driver`,
   nem do `kill` do `hostaddr` (S53c/S53d), nem do `inet`, nem do driver.
2. Em S54D/S54E deu-se ao `inet` (GT-S54D) e ao `rtl8169` (GT-S54E) um `printf`
   com `sys_whoami`.  No ensaio controlado: `inet` = **163879**,
   `rtl8169` = **163877**, `denied request 53` de **131315** -- nenhum deles.
   (O `inet` nao fez `panic`/`assert`: o log dele so' tem o arranque.)
3. O momento do `denied` nao depende do `inet`: cai sempre ~85-90 s depois de
   o desktop ficar pronto, que e' quando acaba o prazo da **sonda de volumes**
   do desktop (`GiroTron Desktop: sonda de volumes lancada (...)`).
4. No codigo: `minix/commands/girotron/girotron_desktop.c`
   - `eolite_boot_scan_poll()` (l. 19906) -> `eolite_scan_sources()` ->
     `eolite_diag_start()` (l. 5668): `fork()`; o filho corre
     `eolite_diag_child()` e acaba em **`_exit(0)`** (l. 5664);
   - o `/usr/bin/girotron` e' ligado com o `libsys` (tem `sef_exit` por
     `__weak_alias(_exit, sef_exit)`), e' arrancado pelo `rc.local`
     (`/usr/bin/girotron --desktop`) -> arvore do `init` -> herda o `priv` do
     `init` (`do_fork.c:107` -> `USER_PRIV_ID`, `priv.h:18` com
     `ROOT_USR_PROC_NR = INIT_PROC_NR`);
   - no `/etc/system.conf` da imagem o `service init` tem `system NONE;`
     (`commands/service/parse.c:891` tira as basic calls) -> **mascara de
     kernel calls = 0** -> `_exit(0)` -> `sef_exit` -> `sys_exit` ->
     `ECALLDENIED` -> `SYSTEM: denied request 53` + `printf("Warning: system
     service %%d couldn't exit")` (stdout do filho com buffer: nunca apareceu)
     + `for(;;) {}` -> o filho fica preso e o desktop nunca recebe o relatorio
     da sonda.  E o mesmo para qualquer `exit()` de um servico SEF criado a
     partir da arvore do `init` (`sh`, `rc.local`, `devmand`...).
5. **Correccao (1 linha, sem codigo)**:
   `/etc/system.conf`, `service init`: `system NONE;` -> `system BASIC;`
   (`_tools/tmp-s54f-conf-fix.py`, marca GT-S54F).

**Ensaios com a correccao** (ambos em QEMU, imagens de ensaio):
- `tmp-s54f-test.img` (experiencia controlada do S53d: driver so', depois
  `inet` + `hostaddr` pendurado SEM kill): `denied=0` em **t1..t20** (sem a
  correccao ia a 1 aos ~13-17 s) -- `_tools/tmp-s53/qwin-s54f/ser.txt`;
- `tmp-s54f-netinit.img` (netinit completo pela lista cega, como no HP, com o
  netinit instrumentado do S53c): `S53C antes de down inet: 0`, `depois de
  down inet: 0`, `depois de down rtl8169_0: 0`, **nenhuma** linha
  `denied`/`panic` nas mensagens, e o netinit acaba
  `estado: CONFIGURADO driver=e1000 ip=10.0.2.15` --
  `_tools/tmp-s53/qwin-s54fnet/ser.txt`.

**Entregavel S54F**: `_tools/downloads/girotron-15b-llama2-final-menu7-model.img`
sha256 `75d63ed59f2031fa35f89d77106d601c2f8f981cdf6b2e925ac7a396bf1b8e7b`
(copia da S51 em `.img.s53-bak`, `24497565...`).  Confirmado no interior da
imagem: `service/inet` sha `7ddca08b...` (a mesma da S51 -- o GT-S54 foi
revertido) e `service/rtl8169` sha `1601541d...` (o do S48); `usr/etc/rc.local`
e' o do repositorio (sem blocos de ensaio); `/etc/system.conf` sem nenhum
`system NONE;` e com `system BASIC;  # GT-S54F` no `service init`.

**Licao para nao repetir**: um `exit()`/`sef_exit()` num servico SEF cujo
`priv` e' o do `init` (`USER_PRIV_ID`) e' NEGADO pelo kernel; o `system NONE;`
do `init` no `system.conf` e' o que poe a mascara a 0 e atinge toda a arvore do
`init`.  Nao se "arranja" isso no `service` (S52) nem no `inet` (S54): e' no
`system.conf`.

## 21. S55 (2026-12-25) -- a sequencia que inicia a interface no HP e o responsavel pela lentidao: o FILHO DA SONDA DE VOLUMES DO DESKTOP

**Ronda so' de documentacao**: nenhum ficheiro de codigo, binario ou imagem foi
tocado.  A entregavel continua a S54F
(`75d63ed59f2031fa35f89d77106d601c2f8f981cdf6b2e925ac7a396bf1b8e7b`).
Resumo numa pagina (tabela de passos + marcadores): `SEQUENCIA-ARRANQUE-HP.md`.

### 21.1 Sequencia que inicia a interface (HP EliteDesk 705 G1, BIOS 2014, Radeon R7)

Ordem real do arranque da imagem S54F, com o sitio no codigo e o marcador que
prova cada passo (registos em `/var/run/girotron-boot.log`,
`/var/run/girotron-desktop.log` e `/var/run/girotron-*.status`):

1. **Monitor de arranque (BOOT)**: menu 1..7; a opcao 1 (por omissao) leva
   `vesa 1024x768x32` e `girotron_usb_controller=ehci+ohci` (inventario
   sec. 8.25).  **Divergencia registada (nao mexida)**: a regra de
   `erros encontrados.md` (l. 30-37 e 528) diz que a entrada 1 leva
   `girotron_usb_controller=ohci` **sem** `girotron_usb_legacy` -- confirmar no
   `BOOT` da imagem antes de fixar a sequencia.
2. **Kernel MINIX non-PAE SMP** -> `init` -> servicos do `/etc/system.conf`
   (`rs`, `ds`, `vm`, `pm`, `sched`, `vfs`, `mfs`, `tty`, `log`, `init`, ...).
   O `service init` tem `system BASIC;  # GT-S54F` (S54F).
3. **`/usr/etc/rc.local start|autoboot`** (na imagem S54F e' o do repositorio,
   `minix/releasetools/girotron-15b-rc.local`, 111 078 B, sha256
   `8891ae96c8ce732a5e482de6ce7d4d184e0851ff7546f290dd2a27320b701e37`;
   conferido no interior da imagem: `_tools/tmp-s54/fin_rc`):
   - `GiroTron: rc.local started` / `VBE handoff=...` (l. 92-93);
   - `girotron_prepare_dev_nodes` (l. 637): limpa pastas vazias e corre o
     `/dev/MAKEDEV` -> `c0d0..c0d3`, `audio`, `mixer` ("nos de bloco
     preparados (MAKEDEV)");
   - `girotron_boot_usb_probe=no` (l. 1037-1040): o arranque **nao** varre o
     disco USB ("pendrive a pedido: F5 no Eolita");
   - rede: **nada** no arranque ("rede a pedido", l. 976);
   - **`launch_desktop &`** (l. 1046):
     * `/bin/service -c -n up /service/fb -dev /dev/fb0` (l. 269) ->
       "framebuffer service requested" -> handoff do VBE
       (`/var/run/girotron-vbe-handoff`, l. 278) -> "launching desktop";
     * `/usr/bin/girotron --desktop >>/var/run/girotron-desktop.log 2>&1`
       (l. 334); se sair com erro -> `launch_vga_ui_fallback`
       (`/usr/bin/girotron --vga-ui`, l. 144);
     * em paralelo (l. 160-177): espera do marcador
       `/var/run/girotron.desktop.ready` (ate' 600 s) e so' depois
       `start_keyboard_services` (l. 596): `/service/input -dev /dev/kbdmux` +
       `/service/pckbd` -> `girotron_input_report` ("entrada kbdmux=...
       mousemux=...");
   - **`(start_hdc_startup) &`** (l. 2217): `devmand` -> PCI (`init_complete=0`)
     -> `at_wini`/`ahci` donos do `/dev/c0d0`; termina em "drivers de disco
     ativos; girotron_hdc nao arranca no boot" (l. 2205-2206);
   - USB: "desativado (aguardando solicitacao no desktop)" (l. 1077-1079).
4. **Desktop** (`minix/commands/girotron/girotron_desktop.c`):
   - abre o framebuffer, pinta o primeiro frame e publica a prontidao:
     `publish_desktop_ready()` (l. 19520) -> `/var/run/girotron.desktop.ready`
     + `GiroTron Desktop: pronto em WxH` (l. 19535);
   - o filho leitor de entrada fecha e **reabre** `/dev/kbdmux` e
     `/dev/mousemux` (l. 19611-19624) -- e' o que devolve teclado/rato quando o
     fd herdado morre;
   - lista de fontes MINIX (RAM-disk e /desktop) **sem um unico `open()` a
     dispositivo** (l. 20150-20153: `eolite_diag_autorun = 0;
     eolite_scan_sources();`);
   - no ciclo, `eolite_boot_scan_poll()` (l. 19906): espera a entrada viva (ou
     `EOLITE_BOOT_SCAN_DELAY`=90 s) **e** o veredicto do disco do rc
     (`/var/run/girotron-hdc-boot.status`, `/var/run/girotron-at-wini.status`;
     tecto `EOLITE_BOOT_SCAN_WAIT_MAX`=180 s) -> `eolite_diag_autorun = 1` ->
     `eolite_scan_sources()` -> `eolite_diag_start()` (l. 5668, `fork()`) ->
     `eolite_diag_child()` (`alarm(20)`, l. 5441; `opendir("/dev")`; censo de
     `/dev`, audio/mixer e `usb_disk*`; linhas `src|`) -> relatorio
     `/tmp/girotron-sonda-volumes.txt` -> `_exit(0)` (l. 5664).

**Estado validado**: e' esta a sequencia que inicia a interface no HP
(imagem S54F).  A sonda de volumes corre **uma** vez no arranque e so' faz
recenseamento de nomes; a montagem FAT/NTFS (e a medicao de espaco livre) fica
para o clique com o botao esquerdo numa unidade do painel «Unidades» do Eolita
(`eolite_diag_request`, l. 6500) ou para o F5 (`eolite_diag_full = 1`,
l. 8961-8981) -- regime de 2026-12-20 (inventario sec. 8.25).

**Observacao (nao mexida)**: a regra de `erros encontrados.md` ainda fala do
`rc.local` de 109 963 B / `10bf8f89...`; a imagem S54F leva o do repositorio,
111 078 B / `8891ae96...`.  Nao se alterou a regra; fica registado o valor
verificado.

### 21.2 Quem causava a lentidao a montar e a instabilidade do teclado/rato

E' o **filho da sonda de volumes do desktop** (`eolite_diag_child()`, o mesmo
que em S54F assinava o `SYSTEM: denied request 53`):

- O VFS do MINIX 3.3 e' **um servidor unico**: enquanto o filho percorre `/dev`
  (comentario do codigo: 551 nos) e faz `open()` + `gfat_mount`/`gntfs_mount` +
  `volume_info` a cada `cNdMpK`, qualquer escrita do desktop (ficheiro ou
  `/dev/fb0`) fica em fila (rc.local l. 1028-1033).
- Nas imagens anteriores a 2026-12-17/20 a sonda repetia-se **45 x 20 s = 15
  minutos** (comentario l. 5047-5053) e nascia logo no primeiro evento de
  rato/teclado: era a "sonda que nunca termina", a "lentidao logo apos a
  interface" (l. 19837-19845) e o relato "a montagem das particoes do HD esta'
  lenta" (l. 5055-5058).
- Sintomas medidos: a interface pintava 12-15 frames e **congelava**, com
  teclado e rato mortos enquanto a sonda durava (rc.local l. 1031-1033); o
  vigia do desktop mostrava o ciclo a **1 Hz** (`iteracoes/s=1`,
  `loop_lentas=4`, l. 19969-19978); no PC real a sonda a correr cedo punha os
  `open()` de `/dev` a' frente da publicacao de `/dev/kbdmux` e
  `/dev/mousemux` e deixava o GiroTron **sem teclado e sem rato**
  (l. 19829-19835 e 20139-20148).
- O mesmo filho, na arvore do `init` e com `system NONE;` no `service init`,
  era quem apanhava o `SYS_EXIT` negado -> `denied request 53` + `for(;;)`
  (S54F, sec. 20).

### 21.3 A sonda NAO foi removida nesta ronda (decisao pendente)

Pedido do operador: **apenas documentar**.  Fica registado que o filho e' hoje
a **unica** origem das linhas `src|` -- sem ele o painel «Unidades» do Eolita
so' mostra «RAM-disk /» e «Ambiente de Trabalho», e o censo de `/dev`
(som/mixer, nomes `usb_disk*`) desaparece.  Opcoes postas ao operador para a
ronda seguinte: (1) tirar so' a sonda automatica do arranque; (2) desligar a
sonda toda (o filho nunca e' lancado); (3) desligar e apagar o codigo
(`eolite_diag_*`, relatorio, linhas «VOLUMES:»/«SONDA») e os testes que o
exigem; (4) manter so' a descoberta de nomes (sem `open`/`mount`/`volume_info`
no filho).

## 22. S56 (2026-12-25) -- HP sem internet: `rtl8169=nao(dl=0)` sem UMA linha dos drivers -- o rc.local prendia o `/usr/etc/rc` (sem `log`/`syslogd`)

### 22.1 O que a sonda do HP mostrou (25-12 16:49, imagem S54F)

`x:/sonda.md`:

```
net  SEM-DRIVER (ver /var/run/girotron-net-pci.log)   ha 2m17s
RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0) virtio_net=nao(dl=0)
mensagens dos drivers (via /var/log/messages):          <-- VAZIO
procs: 5 pm; 7 vfs; 4 rs; 8 memory; 6 sched; 9 tty; 3 ds; 10 mfs; 11 vm;
       12 pfs; 1 init; 20 is; 23 readclock.drv; 32 devman; 517 fb; 552 input;
       567 acpi; 599 pci; 664 ahci; 716 usbd; 725 usb_hid; 539 girotron;
       792..795 getty; 629 cat; 665 girotron; 493 sh; 495 sh;
```

Relato do operador: o 1.o `rede`/`inet` mostrou `INICIANDO E1000` (o
`A-LIGAR driver e1000 (2/4)`), o 2.o deu outra mensagem -- nunca houve IP.

Dois factos novos, e os dois decisivos:

1. **nenhuma linha dos drivers** no fim do `girotron-net.log` (nem
   `rtl8169: ...` nem `e1000: ...`), quando no QEMU (S49/S51) as mesmas linhas
   aparecem sempre que o `inet` chama o DL_CONF;
2. **a lista de processos nao tem `log` nem `syslogd`** -- nem `random`, `pty`,
   `uds`, `ipc`, `printer`, `update`, `cron`, que sao exactamente os servicos
   que o **`/usr/etc/rc`** sobe **depois** de o `rc.local` voltar.

### 22.2 A causa do silencio: o `wait` do worker do boot-log USB prendia o `/usr/etc/rc`

`/etc/rc` faz `sh /usr/etc/rc autoboot`; o `/usr/etc/rc` (imagem:
`_tools/tmp-s56/img-usr-etc-rc`) comeca por carregar o `rc.local`
(`. /usr/etc/rc.local $1`, l. 38-40) e so' **depois** sobe
`random`, `pty`, `uds`, `ipc`, `log -dev /dev/klog`, `printer`, `update`,
`cron` e `syslogd` (l. 173-235).

No `rc.local` (ramo `if [ -f /etc/girotron-bootlog ]`) havia
`wait "$usb_startup_pid"`: o worker do boot-log procura um pendrive com a
particao HDC 0xDA em **20 tentativas de 90 s** (30 min).  No HP (sem pendrive)
o worker fica la' e o `rc.local` **nao volta** -- e' o que a lista de processos
da sonda mostra.  Sem `syslogd` nao ha `/var/log/messages`
(`/var/log` -> `/usr/log`), logo `mensagens_rede` cai no
`[ -r /var/log/messages ] || return 0` e o netinit fica cego: os quatro
`dl=0` nao dizem se o driver nao achou a placa, se ficou preso no `init`, ou se
nem recebeu o DL_CONF.  (No QEMU o worker sai depressa com `exited (127)`;
por isso em laboratorio o `messages` sempre existiu.)

### 22.3 O que o S56 muda (4 ficheiros na imagem)

1. **`usr/etc/rc.local` (GT-S56)**: o `wait "$usb_startup_pid"` passou a
   **espera limitada a 60 s** (`usb_wait`, `kill -0` de 5 em 5 s); ao fim,
   `GiroTron: USB boot-log worker segue em segundo plano (60s); rc.local
   continua`.  O worker continua a correr; o `/usr/etc/rc` segue e sobe
   `log`/`syslogd`.
2. **`service/rtl8169` (GT-S56, `_tools/tmp-s56-rtl8169-patch.py`)**: o driver
   escreve um **rasto em `/var/run/girotron-rtl8169.log`** (`rl_trace()`,
   `open/write/close` sem buffers): `init: comecei`,
   `init: buffers prontos; a anunciar`, `init: anunciado`,
   `DL_CONF recebido (first_time=N)`, `probe: pci_first_dev sem dispositivo` ou
   `probe: devind=N 10ec:8168`, `probe: bar0=0x.. bar1=0x.. irq=N`,
   `probe: registos em I/O 0x..` / `probe: registos em MMIO 0x..` /
   `probe: vm_map_phys(0x..) falhou` / `probe: sem BAR utilizavel`,
   `reset: CR=0x.. (RST=N)`, `reset: TCR=0x.. modelo=..`,
   `init_hw ok: mac=..`, `DL_CONF -> ENXIO (re_seen=N)` / `DL_CONF -> OK`.
   Se o `open` falhar avisa uma vez: `rtl8169: rasto: open ... falhou
   (errno=N uid=N)`.  Os `printf` antigos mantem-se.
3. **`etc/system.conf.d/rtl8169`**: `ipc ... vfs` (o driver passa a poder abrir
   o ficheiro) e **`uid 0;`** -- medido no 1.o ensaio: sem isto o driver corre
   com **uid 12** e o `open` de `/var/run` da' **EACCES (13)**
   (`serial: rtl8169: rasto: open /var/run/girotron-rtl8169.log falhou
   (errno=13 uid=12)`).
4. **`etc/girotron-netinit` (GT-S56)**:
   - `repor_log()` (chamado depois do `repor_devmand`): se
     `/var/log/messages` nao existir, sobe `/service/log -dev /dev/klog` e
     `/usr/bin/syslogd` e diz no log `log/syslogd repostos` ou
     `log/syslogd AUSENTES`;
   - `mensagens_rede()`: quando o ficheiro falta escreve
     `(sem /var/log/messages: log/syslogd nao arrancaram; ver rasto_driver)`;
     o filtro passou a aceitar as **maiusculas** dos drivers (`RTL8169: ...`),
     `inet:`, `eth_` e le 120 linhas (era 80);
   - `rasto_driver()`: `tail -n 12` de `/var/run/girotron-rtl8169.log` no fim do
     log -- no ramo `SEM-DRIVER`, no `SEM-IP` e depois do `VALIDADO` (a sonda
     mostra os ultimos 1536 bytes do `girotron-net.log`);
   - `inet_apontar`: **16 (EBUSY) deixou de ser sucesso** -- o `inet` le o
     `/etc/inet.conf` so' no arranque, logo um 16 e' o inet da tentativa
     anterior (outro driver) e o DL_CONF do candidato novo nunca sairia: agora
     derruba (`bounded 4 service down inet`, 3 s) e sobe outra vez;
   - tecto da prova do DL_CONF: 15 s -> **20 s**.

### 22.4 Ensaios S56 (QEMU do Windows, perfil do HP: q35, Opteron_G5 sem AVX/FMA, ati-vga, NIC e1000, OHCI+kbd+rato, `-smp 1`)

Imagem de ensaio: `_tools/tmp-s56-netdiag.py` (rc.local com um bloco que, 90 s
depois do `desktop.ready`, corre o netinit e imprime tudo no serial) a partir
da `final-s56.img`; runner `_tools/tmp-s56/run-qemu.ps1`; serial em
`_tools/tmp-s56/qwin-s56/ser.txt`.

1. **1.o ensaio (19:2x)**: netinit todo certo (`RESUMO: rtl8169=nao(dl=0)
   e1000=OK`, DHCP `CONFIGURADO ip=10.0.2.15`), mas **sem rasto** do rtl8169 e
   esta linha nas mensagens: `rtl8169: rasto: open
   /var/run/girotron-rtl8169.log falhou (errno=13 uid=12)` -> o `uid 0;` no
   `system.conf.d/rtl8169`.
2. **2.o ensaio (22:24-22:25, imagem final)**:
   - `procs:` com `798 random; 807 pty; 811 uds; 815 ipc; 819 log;
     823 printer; 827 update; 829 cron; 834 syslogd` -- o `/usr/etc/rc`
     completou (prova da espera limitada do rc.local);
   - `log/syslogd presente (/var/log/messages legivel)`;
   - rasto do rtl8169 (sem placa Realtek no QEMU): `init: comecei` ->
     `buffers prontos; a anunciar` -> `anunciado (drv.net.<label>)` ->
     `DL_CONF recebido (first_time=1)` -> `probe: pci_first_dev sem
     dispositivo` -> `DL_CONF -> ENXIO (re_seen=0)`;
   - `e1000` VALIDADO; DHCP DISCOVER/OFFER/REQUEST/ACK ->
     `estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao`; netinit em
     57 s (22:24:49 -> 22:25:46).
   - **Observacao**: com o `syslogd` a funcionar aparece
     `PM: coredump signal 6 for <pid> / girotron` ~90 s depois do desktop
     pronto (o filho da sonda de volumes? `EOLITE_BOOT_SCAN_DELAY`=90 s).  No
     S51 nao aparecia (o `init` tinha `system NONE;` e o filho ficava no
     `for(;;)`); fica para confirmar no HP, agora que ha `/var/log/messages`.

### 22.5 Entregavel S56

`_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
`9341d28c908c7e21c27402f701df6e816708ba420282cfd86f400ca3f1f32697`
(396 361 728 B); S54F em `.img.s55-bak` (`75d63ed5...`).  Dentro da imagem:
`service/rtl8169` 72 313 B sha `35111a6e...`, `etc/girotron-netinit` 42 504 B
sha `34723f50...`, `usr/etc/rc.local` 112 170 B sha `df63150c...`,
`etc/system.conf.d/rtl8169` 859 B sha `2805d581...` (`uid 0;` + `ipc ... vfs`),
`etc/system.conf` (S54F, intacto).  Rebuild: `_tools/tmp-s56-img.py --final`.
Suite: **269 testes, 2 falhas** (as duas pre-existentes de
`test_run_girotron_qemu_image`).

### 22.6 Proximo passo no HP

Correr `rede`/`inet` e tirar a sonda.  Agora o fim do `girotron-net.log` traz
sempre `rasto do driver rtl8169 (...)` com o ponto exacto onde o 8168 para:
`probe: pci_first_dev sem dispositivo` (PCI/ACL),
`probe: bar0=.../registos em I/O|MMIO|vm_map_phys falhou` (BAR),
`reset: CR=...` / `reset: TCR=... modelo=...` (reset/PHY),
`init_hw ok: mac=...` e `DL_CONF -> OK|ENXIO`.

### 23. S57 (2026-12-25) -- indicador USB/NET do topo e prova de Internet

#### 23.1 Sintoma do operador

Depois de `rede`/`inet` o **"USB" do topo piscava** amarelo/cinza (em vez de
ficar amarelo e ser o "NET" a mostrar o estado).  O indicador de rede ficava
amarelo (`CONFIGURADO ... internet=nao`) mesmo com a Internet a funcionar.

#### 23.2 Causa do piscar (`girotron_desktop.c`, `refresh_started_indicators`)

O `access("/var/run/girotron-usbd.started")` era feito em **todas** as
iteracoes do ciclo do desktop (20 Hz).  Enquanto o netinit corre (o VFS do
MINIX e' um servidor unico: `service up/down`, `hostaddr` preso 20 s por
candidato, registos), um `stat` falhado punha o indicador em cinza num frame e
amarelo no seguinte -- o "USB" piscava.

#### 23.3 Correccao GT-S57 no desktop

- marcadores de `/var/run` lidos no maximo **1 vez por segundo** (eram 20/s);
- `usbd_started_seen` **pegajoso** (o marcador e' criado uma vez pelo rc.local
  e nunca removido: depois de visto fica visto);
- `inet_started_seen` precisa de **2 falhas seguidas** para voltar a cinza.

Binario: `/usr/bin/girotron` **771 016 B md5 `a4bf82af...`** (o da imagem S56
era 770 788 B md5 `b168beb9...`), construido de `/root/minix-src` com o objdir
`/root/obj.i386` e o wrapper `_tools/tmp-s57/nbmake-i386-src`.  Ensaio `qwin2`
(45 screendumps a 2.4 s, 108 s, imagem S56 + binario novo): `topo.py` deu
**USB=amarelo(50) NET=amarelo(46) em todos os 45** -- sem piscar.

Ensaio `qnet62` (imagem de ensaio S57, 70 screendumps a 2.4 s a partir do
marcador do serial, `_tools/tmp-s57/seq.py`): 51 shots `USB=amarelo
NET=amarelo` e 19 shots `USB=amarelo NET=verde` -- o USB nunca mudou de cor e o
NET passou a verde quando o endereco publico respondeu (`conectividade:
internet`).  Montagem de prova: `_tools/tmp-s57/S57-topo-USB-NET.png`
(`montage.py`, 4 faixas do topo: `shot-002`, `shot-050`, `shot-052`,
`shot-069`).

#### 23.4 Rede: `netstat` nao existe e a prova de Internet nunca era feita

O netinit tirava o gateway de `/usr/bin/netstat -rn`; **nao ha `netstat` nesta
imagem** (nem `/sbin` nem `/usr/bin`), portanto `gw` ficava sempre vazio, o
`ping` ao endereco publico ficava dentro de `if [ -n "$gw" ]` e o estado era
sempre `internet=nao` (`conectividade: nao (gw=desconhecido)`), mesmo com a
Internet a funcionar.  Correccao: sem gateway conhecido tenta-se o endereco
publico com `/sbin/ping` **directo** -- `8.8.8.8` x2 e `1.1.1.1` -- com
**`-w 3`** (o `ping` do MINIX espera 10 s por omissao, `maxwait`).

#### 23.5 Prova tardia (GT-S57, 4c do netinit) -- resultado no QEMU

No ensaio `qnet59` o ping feito pelo netinit logo depois do ACK do DHCP deu
`1 packets transmitted, 0 packets received` e, ~90 s mais tarde na mesma
sessao, o mesmo ping respondeu (`64 bytes from 8.8.8.8 ... ttl=255`): o
endereco existe **antes** de a rota por omissao existir (o `dhcpd` do MINIX
anuncia o router ao proprio `inet` por IRDP, `icmp_advert`).

Em vez de segurar o netinit (e o lock) mais um minuto, fica uma prova em
**segundo plano**: `sleep 5` e depois `/sbin/ping -c 1 -w 2 8.8.8.8` a cada
5 s, no maximo 30 vezes (150 s).  **So'** escreve se o estado ainda for o
`CONFIGURADO ... internet=nao` que o proprio script acabou de escrever (um
netinit novo ou um `SEM-IP` nao e' sobrescrito):

```
conectividade tardia: 8.8.8.8 respondeu ao fim de 5 s
CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet
rede: CONFIGURADO ip=10.0.2.15 internet=internet (tardia)
```

Ensaio `qnet60` (`_tools/tmp-s57/qnet60/ser.txt`, imagem de ensaio
`tmp-s57-netdiag.img` = S57 + bloco de diagnostico): `estado:
CONFIGURADO driver=e1000 ip=10.0.2.15 internet=nao` (l. 370) ->
`internet=internet (tardia)` (l. 387) -> ficheiro de estado final
`CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet` (l. 407) e o log
`conectividade tardia: 8.8.8.8 respondeu ao fim de 5 s` (l. 414).

#### 23.6 Linhagem sem 64 bits

- `_tools/tmp-s57/scan64.py` (RAM-root `final.mfs`): 606 directorios,
  5789 ficheiros, **603 ELF i386, 0 ELF 64 bits**, 0 de outro tipo; 285
  ficheiros de texto com marcas de 64 bits -- sao cabecalhos e manuais da
  arvore MINIX (`/usr/include/sys/elf64.h`, `/usr/include/sys/exec_elf.h`,
  `/usr/man/man7/mandoc_mdoc.7`, `/usr/sbin/postinstall`, ...), nao
  artefactos.  Veredicto: `OK: nenhum ELF 64 bits na RAM-root`.
- `scan64img.py` (imagem crua `final-s57.img`): 13 ELF i386, **0 ELF 64
  bits**, 7 "ELF de outro tipo" = falsos positivos do varrimento cru
  (`classe=117 maquina=257`, `classe=0 maquina=27765`).  Veredicto: `OK`.
- `scan64iso.py` (modulos do ISO: `KERNEL`, `MOD01_DS` ... `MOD11_INIT`):
  12 modulos, todos `ELF classe=1 maquina=3` (i386), **0 de 64 bits**
  (`MOD06_MEMORY` 85 056 328 B e' a RAM-root comprimida, coberta pelo
  `scan64.py`).  Veredicto: `OK: o ISO nao tem ELF 64 bits`.

Relatorios: `_tools/tmp-s57/scan64.txt`, `scan64img.txt`, `scan64iso.txt`.

#### 23.7 Testes

`_tools/tests/test_girotron_netinit.py` (prova publica sem gateway, `-w 3`,
prova tardia 4c), `test_girotron_rtl8169_trace.py` (S56),
`test_girotron_rc_local.py` (espera limitada), `test_girotron_uiG_regressions.py`
(1 Hz + pegajoso + 2 falhas).  Suite: **272 testes, 2 falhas** -- as duas
pre-existentes de `test_run_girotron_qemu_image`
(`test_auto_boot_hcd_flag_selects_the_matching_menu_row`,
`test_auto_boot_menu_selection_matches_controller_keys`).

#### 23.8 Entregavel S57

`_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
`2130278cff60cf26e80c88d6fd549e3130ce4ee71145d014225925fb9ed51e52`
(396 361 728 B); S56 em `.img.s56-bak` (`9341d28c...`).  Dentro da
imagem: `usr/bin/girotron` 771 016 B md5 `a4bf82af...`,
`etc/girotron-netinit` 45 651 B sha256 `aa0de15b...` (S57, com o item 4c),
`usr/etc/rc.local` 112 170 B sha256 `df63150c...` (S56, sem marcas S57),
`service/rtl8169` 72 313 B (S56), `etc/system.conf.d/rtl8169` (S56),
`etc/system.conf` (S54F, intacto).  Rebuild: `_tools/tmp-s57-img.py --final`.

#### 23.9 Proximo passo no HP

1. `rede` (ou iniciar a rede) e esperar os ~80 s do netinit; o topo tem de
   ficar com **USB amarelo fixo** e o **NET a passar cinza -> amarelo ->
   verde** (verde quando a prova tardia apanhar o endereco publico).
2. Sonda: `/var/run/girotron-net.status`, fim de `/var/run/girotron-net.log`
   (`conectividade`, `conectividade tardia`, `rasto do driver rtl8169`).
3. Se o rtl8169 continuar `DL_CONF -> ENXIO`, o rasto diz o ponto exacto
   (sec. 22.6).

## 24. S58 (2026-12-26) -- o PCI nao mostrava a placa do HP ao rtl8169; o ACL passa a ser por CLASSE e o servidor PCI a varrer o bus que numera

### 24.1 As duas sondas do HP (26-12, imagem S57)

Sonda 1 (`x:/sonda.md`, 10:24:10, logo depois de `rede`), `girotron-net.log`:

```
a testar /service/rtl8169
driver=rtl8169 anunciou-se (exit=0)
inet ativo com rtl8169 (tentativa 1)
DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
DRIVER-FALHOU driver=rtl8169 (dl falhou, exit=0)
mensagens depois de derrubar rtl8169:
Dec 26 10:23:30 minix kernel: rtl8169: DL_CONF recebido
Dec 26 10:23:30 minix kernel: rtl8169#0: sem placa (re_seen=0) -> DL_CONF ENXIO
a testar /service/e1000
...
inet ativo com e1000 (tentativa 1)        <- e depois o panic
```

Sonda 2 (`x:/sonda-1.md`, 10:25:26), fim do log e `rasto do driver rtl8169`:

```
SEM-DRIVER: sem inventario PCI (procfs nao montado); a lista cega nao
            validou nenhum driver
RESUMO: rtl8169=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0) virtio_net=nao(dl=0)
mensagens dos drivers (via /var/log/messages):
Dec 26 10:24:01 minix kernel: e1000(196646): panic: sys_irqsetpolicy failed: -1
Dec 26 10:24:49 minix kernel: virtio_net(196654): panic: virtio-net: No device found
rtl8169: DL_CONF recebido (first_time=1)
rtl8169: probe: pci_first_dev sem dispositivo
rtl8169: DL_CONF -> ENXIO (re_seen=0)
```

e `girotron-pci-init.log` (ultimos 2048 B): 4 buses varridos
(`probe_bus_entered=0,1,2,3`), 28 dispositivos (`record_irq_begin=27`, o
ultimo em `bus=3` com IRQ 19 pela ACPI), `pci_intel_init=0`, `init_complete=0`
-- **sem um unico `vid:did` e sem o ACL com que o PCI respondeu ao driver**
(o ficheiro era `probe_bus_slot` x 1024 linhas, 4 buses x 256 slots).

### 24.2 O que as sondas provaram

1. **o servidor PCI terminou bem e viu 28 dispositivos**; o rtl8169 e' que
   recebeu **0** do `pci_first_dev` (`probe: pci_first_dev sem dispositivo`) ->
   o `visible()` do PCI (ACL `pci device` de 10 IDs no
   `/etc/system.conf.d/rtl8169`) nao aceitou a placa do HP, **ou** o
   dispositivo nunca chegou a `pcidev[]` (ponte com Secondary Bus Number a 0:
   o `do_pcibridge` faz `continue` nesse caso e o `complete_bridges()`
   numerava o bus **sem nunca o varrer**).
2. **o e1000 panicava** por uma razao nossa: sem placa detectada
   (`E1000_DETECTED` a 0) o `e1000_init()` chamava o `e1000_init_hw()`, que
   faz `sys_irqsetpolicy(e->irq=0, ...)` -> `EPERM` (-1) -> `panic`.  Um driver
   de rede responde `DL_CONF_REPLY` com `ENXIO` (como o rtl8169).
3. **o virtio_net panicava** (`panic("virtio-net: No device found")`).
4. **o `hostaddr` ficava pendurado 20 s** mesmo com o driver a responder ENXIO
   em <1 s (o inet fica em limbo: `net/inet/generic/eth.c`, NWIOGETHSTAT
   suspenso), o que fazia cada candidato custar 20 s.

### 24.3 O que o S58 muda (4 binarios + 1 conf + o netinit)

1. **`service/pci`** (`_tools/tmp-s58-pci-patch.py`, GT-S58):
   - `pci_trace()` (livre, variadico) no mesmo `/var/run/girotron-pci-init.log`:
     `dev <ind> <bus>.<dev>.<func> <vid>:<did> sub <subvid>:<subdid> cls b/s/i`,
     `bridge_bus0 dev=N`, `bridge_probe ind=.. busnr=.. dev=..`,
     `complete_bridge ind=.. busnr=.. dev=..`, `acl entry=.. label=.. endpoint=..
     nrdev=.. nrcls=..`, `first_dev caller=.. acl=.. nrdev=.. nrcls=..`,
     `first_dev result=.. devind=..`, `next_dev ...`, `reserve ...`;
   - **sai o `probe_bus_slot`** (1024 linhas que tapavam a parte util na janela
     de 2048 B da sonda);
   - `complete_bridges()`: depois de numerar o bus, **habilita a ponte**
     (`PCI_CR_IO_EN | PCI_CR_MEM_EN | PCI_CR_MAST_EN`) e chama `probe_bus(i)`
     + `do_pcibridge(i)` -- um dispositivo atras de uma ponte que o firmware
     deixou a 0 passa a entrar em `pcidev[]` (e o `complete_bars()` que vem a
     seguir trata dos BAR).
2. **`service/rtl8169`** (`_tools/tmp-s58-rtl8169-patch.py`, GT-S58): o
   `rl_probe()` percorre **todos** os dispositivos visiveis e aceita so'
   `rl_aceita(vid, did)` = Realtek `10ec:*` (menos o `8139`, que tem o seu
   driver) e as marcas do ACL antigo (`1186:4300`, `1259:c107`, `1385:8169`,
   `16ec:0116`, `1737:1032`); cada visivel vai para o rasto
   (`probe: visivel devind=N vvvv:dddd`) e o rasto e' **truncado** no arranque
   de cada instancia (`unlink`).
3. **`service/e1000` + `service/virtio_net`** (`_tools/tmp-s58-netdrv-patch.py`,
   GT-S58): sem placa respondem `DL_CONF_REPLY` com `ENXIO` em vez de `panic`
   (`e1000#0: sem placa Intel no PCI -> DL_CONF ENXIO`); guarda de vendor no
   e1000 (`vid == 0x8086`); no virtio_net `net_dev == NULL` e' o estado "sem
   placa" (laco e `notify` guardados).
4. **`etc/system.conf.d/rtl8169`**: `pci class 2/0;` (Ethernet, qualquer ID)
   **alem** dos 10 `pci device`.  O filtro da placa passa a ser o driver; o
   ACL deixa de esconder a placa se o ID do 8168 do HP nao for um dos 10.
5. **`etc/girotron-netinit`** (GT-S58):
   - `conta_sem_placa <candidato>`: conta as marcas daquele candidato no
     `/var/log/messages` (`<cand>.*ENXIO`, `<cand>.*sem placa`,
     `<cand>.*No device found`) e no rasto do rtl8169 (`DL_CONF -> ENXIO`,
     ficheiro truncado em cada arranque do driver).  A contagem e' tirada em
     `tentar_candidato` **antes** do `service up` (o DL_CONF pode chegar
     durante o `inet_apontar`); no laco do `hostaddr` compara-se: se crescer,
     mata-se o `hostaddr` e passa-se ao candidato seguinte --
     `DL_CONF: o driver rtl8169 respondeu ENXIO (sem placa) em 1s`;
   - `rasto_pci`: no fim do `girotron-net.log` (via `rasto_driver`) vao as
     linhas `cls 02/` (placas de rede!), `cls 06/04` (pontes), `acl`,
     `first_dev`, `reserve`, `complete_bridge`, `bridge_bus0` e o numero de
     dispositivos vistos;
   - `bounded 4 /bin/service down "${1}_0"` (era 2: no ensaio deu 124).

### 24.4 Ensaios S58 no QEMU do Windows (perfil do HP: q35, Opteron_G5 sem AVX/FMA, ati-vga, NIC e1000, OHCI+kbd+rato, `-smp 1`)

Imagem de ensaio: `_tools/tmp-s58-netdiag.py` a partir de `tmp-s58/final-s58.img`;
runner `_tools/tmp-s58/run-qemu.ps1`; serial em `tmp-s58/qwin-s58*/ser.txt`.

1. **qwin-s58 (12:0x)**: o rasto novo funciona -- `dev 2 0.2.0 8086:100e sub
   1af4:1100 cls 02/00/00`, `acl entry=2 label=rtl8169_0 endpoint=163877
   nrdev=10 nrcls=1`, `first_dev caller=163877 acl=1 nrdev=10 nrcls=1`,
   `first_dev result=1 devind=2`; o rtl8169 **ve** o e1000
   (`probe: visivel devind=2 8086:100e`), rejeita-o
   (`probe: sem placa Realtek suportada (ver visiveis)`) e responde ENXIO;
   e1000 validado, DHCP `10.0.2.15`, ping ao gw e ao 8.8.8.8 OK, prova tardia
   -> `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`.  **Mas** o
   netinit esperou os 20 s do hostaddr: o ENXIO ja' estava no rasto ANTES de o
   `dl_conf_probe` contar (`sp_antes`).
2. **qwin-s58b (15:39-15:41)**, depois de a contagem passar a ser por candidato
   e tirada em `tentar_candidato`:
   `DL_CONF: o driver rtl8169 respondeu ENXIO (sem placa) em 1s` -- netinit de
   **93 s -> 60 s**; `derrubar rtl8169: service down rtl8169_0 exit=124`
   (corrigido com `bounded 4`).
3. **qwin-s58c (16:27-16:28, imagem final)**: `DL_CONF: o driver rtl8169
   respondeu ENXIO (sem placa) em 1s`, `derrubar rtl8169: service down
   rtl8169_0 exit=0`, netinit **65 s** (16:27:39 -> 16:28:44), `ping gw rc=0`,
   `OK ao fim de 0 x 5 s` para o 8.8.8.8, estado final
   `CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet`; sem um unico
   `panic`.  Topo (screendumps, `_tools/tmp-s57/topo.py`): `s58-00.ppm`
   USB=amarelo NET=cinza, `s58-02.ppm` USB=amarelo NET=amarelo,
   `acordado.ppm` USB=amarelo **NET=verde**.
   Montagem: `_tools/tmp-s58/S58-rede-PCI-ACL.png` (1152x318, 3 faixas).

### 24.5 Testes

Novo `_tools/tests/test_girotron_s58_rede_pci.py` (9 testes): patch do PCI
(rasto, `complete_bridges` a varrer, sem `probe_bus_slot`), patch do rtl8169
(`rl_aceita`, `visivel`, `unlink`, idempotencia), e1000/virtio (ENXIO em vez de
panic), netinit (`conta_sem_placa` antes do `service up`, `rasto_pci`,
`bounded 4`) e a imagem (`pci class 2/0`).  Ajustado
`test_girotron_netinit.test_driver_needs_dl_conf_proof` (`dl_conf_probe "$1"`).
Suite: **281 testes, 2 falhas** -- as duas pre-existentes de
`test_run_girotron_qemu_image`.

### 24.6 Entregavel S58

`_tools/downloads/girotron-15b-llama2-final-menu7-model.img` sha256
`91d1edce3af77904efbd08ed1a4d583a29e2f0d6e2d52579378a0f7ad63552e6`
(396 361 728 B); S57 em `.img.s57-bak` (`2130278c...`).  Dentro da imagem:
`service/pci` 250 916 B sha256 `86857e9e...`, `service/rtl8169` 72 713 B
`fafc23c9...`, `service/e1000` 62 396 B `32d28bb7...`, `service/virtio_net`
66 826 B `5c3d3609...`, `etc/girotron-netinit` 49 567 B sha256
`0a601737...`,
`etc/system.conf.d/rtl8169` com `pci class 2/0;`, `usr/bin/girotron` e
`usr/etc/rc.local` (S57/S56, intactos).  Rebuild:
`sh _tools/tmp-s58-build.sh` (WSL, arvore `/root/minix-nonpae-fix-ps2`) e
`_tools/tmp-s58-img.py --final`.  `scan64img.py`: `OK: nenhum ELF 64 bits`.

### 24.7 Proximo passo no HP

1. Instalar a S58 e correr `rede`.
2. No fim de `/var/run/girotron-net.log` (e no `girotron-pci-init.log`): o
   rasto `dev ... cls 02/00/00` traz **o ID verdadeiro da placa do HP** e o
   `acl entry=.. label=rtl8169_0 ... nrcls=1` mostra o ACL por classe.
   - se aparecer `probe: visivel devind=N 10ec:xxxx` + `DL_CONF -> OK`: rede a
     funcionar com rtl8169;
   - se aparecer `dev ... cls 02/00/00` mas nenhum `10ec`: o ID nao e' Realtek
     -> nao ha driver Broadcom no MINIX: parar e falar com o operador;
   - se **nao houver** nenhum `cls 02/00/00` no rasto: a placa continua fora da
     tabela do PCI -> ver `complete_bridge`/`bridge_bus0` no rasto (ponte) e o
     `dev` da ponte (o bus pode ter ficado sem numero).
3. O netinit agora falha o rtl8169 em ~1 s quando nao e' a placa, por isso a
   sonda mostra o resultado final em ~1 minuto em vez de ~2.

## 25. S59 (2026-12-26): a placa do HP e' uma Broadcom BCM5762 -> driver novo

### 25.1 O que a sonda S58 (HP, 14:32/14:34) provou

O rasto do PCI entregou o ID verdadeiro:

    dev 27 3.0.0 14e4:1687 sub 103c:2215 cls 02/00/00
    acl entry=2 label=rtl8169_0 endpoint=163875 nrdev=10 nrcls=1
    first_dev caller=163875 acl=1 nrdev=10 nrcls=1
    first_dev result=1 devind=27

e o rasto do rtl8169:

    rtl8169: probe: visivel devind=27 14e4:1687
    rtl8169: probe: sem placa Realtek suportada (ver visiveis)
    rtl8169: DL_CONF -> ENXIO (re_seen=0)

Ou seja: o ACL por classe do S58 funcionou (o driver VIU a placa), o filtro do
driver rejeitou-a (nao e' `10ec:*`) e o ENXIO chegou ao netinit em 1 s.
`14e4:1687` = **Broadcom BCM5762** (NetXtreme, sub 103c:2215 = HP).  Nao ha
driver Broadcom no MINIX (`drivers/net`: rtl8139, rtl8169, e1000, virtio_net,
atl2, fxp, dp8390, dp158x/dec21140A, orinoco, lance) -- o ramo "sem driver
Broadcom" do S58 (sec. 24.7) e' que se aplicou.

### 25.2 O driver (service/bcm5762, GT-S59)

Nucleo tg3 do **iPXE** (`src/drivers/net/tg3/tg3.c`, `tg3_hw.c`, `tg3_phy.c`,
`tg3.h` -- GPL2, derivado do tg3 da Linux/Broadcom) portado para userland
MINIX, com a ligacao `libnetdriver` do rtl8169 (DL_CONF/DL_READV_S/DL_WRITEV_S/
DL_GETSTAT_S, estados BCF_*, `suspend` do leitor, `reply`).  O que o tg3 da
Linux 6.6 faz de diferente para o ASIC **5762** foi acrescentado:

  - ID `14e4:1687` e `ASIC_REV_5762` (0x5762);
  - o ASIC le-se em `TG3PCI_GEN2_PRODID_ASICREV` (nao no PRODID normal);
  - `57765_PLUS` (como o 57765/57766/5717) -> CPMU_PRESENT, dma_rwctrl
    `DMA_RWCTRL_DIS_CACHE_ALIGNMENT`, tamanhos/limites dos aneis;
  - PHY ID `0x85803780` (`TG3_PHY_ID_BCM5762`) na lista dos conhecidos;
  - `TG3_DEF_MAC_MODE`/`rx_mode` iguais aos do iPXE (aceita multicast e
    broadcast, guarda o VLAN tag).

Pecas do driver (ficheiro unico `bcm5762.c`, escrito em 7 partes em
`_tools/tmp-s59/src/bcm5762/` e montado por `_tools/tmp-s59-adapt.py`):

  1. rasto proprio em `/var/run/girotron-bcm5762.log` (como o rtl8169, S56),
     truncado em cada arranque; se o open falhar cai para `printf`
     (`/var/log/messages`, que a sonda le);
  2. shim PCI (`bcm_r8/r16/r32`, `bcm_w8/w16/w32`, `bcm_find_cap`) sobre
     `pci_attr_r*/w*` do libsys (o driver recebe o `devind` do ACL
     `pci device 14e4:1687; pci class 2/0;`);
  3. DMA de um so' bloco contiguo (`alloc_contig`): status block (4 K), anel
     produtor std 512x32 B, anel de retorno 512x32 B, anel TX 512x16 B,
     16 buffers de RX e 32 de TX de 2048 B (~150 KB); alocador `bcm_dma_alloc`;
  4. `bcm_init_hw()`: `pm_cap` (ver 25.3) -> `tg3_get_invariants()` (que faz
     `tg3_mdio_init` + `tg3_phy_probe`) -> `tg3_init_bufmgr_config()` ->
     `tg3_get_device_address()` (MAC do SRAM/NVRAM; se invalido usa
     `02:47:54:00:57:62`) -> halt se o seu DMA estiver ligado ->
     `tg3_init_hw(tp, 1)` (reset do chip + `tg3_reset_hw`, que enche os BDINFO,
     o `__tg3_set_rx_mode`, o `tg3_setup_phy` e o autoneg) -> `bcm_post_rx()`
     (16 descritores) -> `tg3_enable_ints()`;
  5. RX: `bcm_rx_complete()` le o `rx_producer` do status block, copia o
     `opaque` (indice do descritor) e o comprimento para uma fila de 16
     pendentes; `bcm_readv_s()` copia para o cliente e SO' ENTAO repoe o
     descritor (`bcm_rx_done`: `TG3_RX_STD_PROD_IDX_REG`);
  6. TX: `bcm_writev_s()` copia para o buffer, poem a 60 B, `tg3_set_txd(...,
     TXD_FLAG_END)`, avanca `tx_prod` e escreve o mailbox;
     `bcm_tx_complete()` le `idx[0].tx_consumer`;
  7. interrupcoes (INTx): `bcm_handler()` escreve 1 no `int_mbox` (ACK),
     limpa `SD_STATUS_UPDATED`, `tg3_poll_link`, tx/rx, e rearma com
     `last_tag << 24` (como o `tg3_interrupt_tagged` da Linux);
  8. relogio de 1 s: `tg3_setup_phy()` enquanto o link nao sobe (para arrancar
     o autoneg e reportar), e acorda o inet se houver pacotes pendentes;
  9. `tg3_init_rings()` (estava no tg3.c do iPXE) passou para o bcm5762.c.

### 25.3 Duas armadilhas apanhadas na revisao (antes de ir para o HP)

  - **`pm_cap` a 0**: o `tg3_get_eeprom_hw_cfg()` le/escreve
    `tp->pm_cap + PCI_PM_CTRL`; com `pm_cap == 0` isso caia' no `PCI_COMMAND`
    (offset 4) e limpava `IO|MEM` -> a placa ficava sem BAR.  O iPXE nao o
    preenchia (nunca usava o MMIO depois); o bcm5762 preenche-o antes do
    `tg3_get_invariants()` (`tp->pm_cap = bcm_find_cap(tp->pdev, 0x01)`);
  - **`vsnprintf`/`snprintf` a falhar ou `open` do rasto a falhar** (o ensaio
    qwin-s59d mostrou o rasto ausente): o `bcm_num()` passou a dizer o errno
    (uma vez) e a cair para `printf` -- o rasto fica sempre visivel, em
    /var/run ou em /var/log/messages.

### 25.3.1 O que o ensaio qwin-s59f (QEMU) mostrou -- e as duas correccoes

O primeiro ensaio com o rasto a cair para `printf` mostrou o errno verdadeiro:

    bcm5762: rasto: open /var/run/girotron-bcm5762.log falhou (errno=13 uid=12)
             ; alternativa /tmp/girotron-bcm5762.log fd=-1

  - **errno=13 = EACCES e uid=12**: um servico do MINIX nao corre como root.
    O `commands/service/parse.c` (`do_config`) poe `rss_uid` a
    `SERVICE_LOGIN` (uid 12) e o `/var/run` do `rc.local` e' `0755` do root,
    tal como o `/tmp` da imagem (`0o40755`).  Logo `open(..., O_CREAT)` de um
    driver da' EACCES -- e' por isso que o rtl8169 do S56 so' escrevia quando
    o ficheiro JA' existia (na imagem/arranque anterior).  Correccao no
    netinit: `preparar_rasto()`, chamada no principio de `tentar_candidato`,
    cria `/var/run/girotron-rtl8169.log`, `/var/run/girotron-bcm5762.log` e
    `/tmp/girotron-bcm5762.log` como root e da'-lhes `chmod 666`.  O drivers
    fazem `unlink()` no init mas, como uid 12 nao apaga dentro do /var/run do
    root, o ficheiro fica e o `open(O_APPEND)` passa a funcionar.  O `printf`
    continua a ir para o /var/log/messages (rede de seguranca).
  - **linhas com lixo** (`Høÿïù8…bcm5762: init: buffers prontos`): depois de
    `buf[n++] = '\n'` a string ficava **sem NUL** (o `\n` caia por cima do NUL
    que o `vsnprintf` tinha escrito) e o `printf("%s", buf)` lia lixo da
    pilha.  O rtl8169 nunca deu por isso porque so' escrevia no ficheiro com
    `write(fd, buf, n)` (comprimento explicito).  Correccao em `bcm_num`:
    `buf[n] = '\0';` depois do `'\n'`.

### 25.4 Ensaio em QEMU (perfil do HP, NIC e1000) -- qwin-s59e

Com a imagem final S59 (o QEMU nao emula Broadcom, por isso aqui o que se
prova e' o encaixe: o driver arranca, ve' a placa errada, diz ENXIO em 1 s, e
o netinit segue para o e1000):

    rede: driver rtl8169 (1/5) ... DL_CONF nao fechou (driver sem placa)
    rede: driver bcm5762 (2/5)
    up bcm5762: /bin/service up /service/bcm5762 -label bcm5762_0 ...
    driver=bcm5762 anunciou-se (exit=0)
    inet.conf: eth0 bcm5762 0 { default; };
    DL_CONF: o driver bcm5762 respondeu ENXIO (sem placa) em 1s
    DRIVER-FALHOU driver=bcm5762 (dl falhou, exit=0)
    derrubar bcm5762: service down bcm5762_0 exit=0
    rede: driver e1000 (3/5) ... CONFIGURADO ip=10.0.2.15 internet=internet

e no rasto do PCI: `acl entry=2 label=bcm5762_0 ... nrdev=1 nrcls=1`,
`first_dev caller=.. acl=1 nrdev=1 nrcls=1`, `first_dev result=1 devind=2`
(o e1000).  O `/var/run/girotron-bcm5762.log` nao apareceu nesse ensaio (o
`open` deu EACCES -- ver 25.3.1 e 25.5).

### 25.5 Ensaio final (qwin-s59g) e entregavel

Depois de `preparar_rasto()` (chmod 666 dos 3 ficheiros de rasto) e do NUL da
linha, o ensaio `qwin-s59g` no QEMU (perfil do HP, NIC e1000) deu:

    rede: driver rtl8169 (1/5) -> DL_CONF nao fechou (driver sem placa)
    rede: driver bcm5762 (2/5) -> DL_CONF nao fechou (driver sem placa)
    rede: driver e1000 (3/5)   -> CONFIGURADO ip=10.0.2.15 internet=internet
    log: DL_CONF: o driver bcm5762 respondeu ENXIO (sem placa) em 1s
    log: RESUMO: rtl8169=nao(dl=0) bcm5762=nao(dl=0) e1000=OK

e o rasto do driver passou a existir, inteiro e sem lixo:

    --- rasto do driver bcm5762 (/var/run/girotron-bcm5762.log):
    bcm5762: init: comecei (instance=0)
    bcm5762: init_buf: 151552 bytes contiguos em 0x26a60000
    bcm5762: init: buffers prontos; a anunciar
    bcm5762: init: anunciado (drv.net.<label>)
    bcm5762: probe: visivel devind=2 8086:100e
    bcm5762: probe: sem Broadcom BCM5762 (ver visiveis)
    bcm5762: DL_CONF recebido (first_time=0)
    bcm5762: DL_CONF -> ENXIO (seen=0)

(o rtl8169 tambem passou a ter o seu `/var/run/girotron-rtl8169.log` completo, o
que confirma que a falta do ficheiro era so' o EACCES do uid 12).

Inventario do entregavel S59 (imagem
`_tools/downloads/girotron-15b-llama2-final-menu7-model.img`):

  - `service/bcm5762` -- 108106 B, sha256
    `7d52b6a3c30ce794d2d6c6b47951890ce4443ffadeb34d42207bf7a52cde2b33`
    (fonte da arvore `/root/minix-nonpae-fix-ps2/minix/drivers/net/bcm5762`,
    objdir `/root/obj.i386-nonpae`; 0 warnings);
  - `etc/system.conf.d/bcm5762` -- 407 B (`pci device 14e4:1687; pci class 2/0;`);
  - `etc/girotron-netinit` -- 52208 B (bcm5762 na lista cega em 2.o, `($i/5)`,
    `conta_sem_placa` proprio, `preparar_rasto()` e `rasto_driver` com queda para
    `/tmp` e para as linhas do `/var/log/messages`).

  - Entregavel: sha256
    `8c29a8e7d818366c4722c434394b7913c91143eb37573b4b6fbb53319c076587`
    (S58 em `.img.s58-bak`, sha256 `91d1edce...`); `scan64img.py`:
    `VEREDICTO: OK: nenhum ELF 64 bits na imagem`.
  - Provas: `_tools/tmp-s59/qwin-s59e/ser.txt`, `qwin-s59f/ser.txt` e
    `qwin-s59g/ser.txt`; cartao `_tools/tmp-s59/S59-bcm5762.png` (gerado por
    `_tools/tmp-s59/prova.py`).
  - Testes: `_tools/tests/test_girotron_s59_bcm5762.py` (19 OK); suite completa
    `python3 -m unittest discover` -> **299 testes, 2 falhas** (as duas
    pre-existentes de `test_run_girotron_qemu_image`); a suite da rede (7
    modulos: netinit, s58, s59, net_pci, rtl8169_trace, sonda, rc_local) -> 141
    OK.

### 25.6 O que fica por provar (so' no HP)

O QEMU nao emula Broadcom: aqui prova-se o encaixe (arranca, filtra o vendor,
ENXIO em 1 s, netinit segue, rasto inteiro).  No HP o que tem de aparecer no
fim do `girotron-net.log` e' `bcm5762: probe: visivel devind=27 14e4:1687`
(nao "sem Broadcom"), depois `tg3_get_invariants`/PHY 0x85803780/MAC no rasto e
o `DL_CONF ok` do `hostaddr`; se falhar, o rasto em `/var/run` (ou as linhas
`bcm5762` do `/var/log/messages`) diz o ponto exacto.

## 26. S60 (2026-12-27): a sonda do HP com a S59 -- o `inet` nao subiu (EINVAL
##     do VFS) e o `sh` do netinit morreu com o lock na mao

### 26.1 A sonda (HP, 27-12 09:19:46, imagem S59)

`x:/sonda-1.md`, `x:/girotron-bcm5762.log` e `x:/girotron-rtl8169.log`.
O `/var/run/girotron-net.log` (ultimos 1536 B; a ultima escrita e' as 09:17:29):

```
is de derrubar rtl8169:
Dec 27 09:17:11 minix kernel: rtl8169: DL_CONF recebido
Dec 27 09:17:11 minix kernel: rtl8169#0: sem placa (re_seen=0) -> DL_CONF ENXIO
a testar /service/bcm5762
up bcm5762: /bin/service up /service/bcm5762 -label bcm5762_0 -args ... exit=1
service(bcm5762) disse:
service: fatal error: no passwd file entry for 'service'
up bcm5762: 2.a tentativa com -c (RSS_COPY)
driver bcm5762: exit=0 (com -c)
driver=bcm5762 anunciou-se (exit=0)
inet.conf: eth0 bcm5762 0 { default; };
"/usr/pkg/etc/system.conf.d/inet", line 1: Invalid argument
/etc/girotron-netinit: cannot create /tmp/girotron-bounded.829: error 22
comando: /bin/service up /service/inet -dev /dev/ip terminou sem status (VFS EINVAL?); sem esperar o tecto
INET-TENTATIVA 1/3 falhou (exit=125) com bcm5762
service: fatal error: no passwd file entry for 'service'
comando: /bin/service up /service/inet -dev /dev/ip exit=1
INET-TENTATIVA 2/3 falhou (exit=1) com bcm5762
service: fatal error: no passwd file entry for 'service'
comando: /bin/service up /service/inet -dev /dev/ip exit=1
INET-TENTATIVA 3/3 falhou (exit=1) com bcm5762
INET-FALHOU: o inet nao subiu com bcm5762 (3 tentativas, exit=1)
candidato bcm5762: o inet falhou (tentativa 1/2); repetir
derrubar bcm5762: service down bcm5762_0 exit=0      <- FIM do log (09:17:29)
```

O resto da sonda:

| | |
|---|---|
| `net` | `A-LIGAR driver bcm5762 (2/5)` ha 2m30s (e' o que o `ping` imprime) |
| rasto do bcm5762 | 4 linhas de `init` e **nenhum `DL_CONF recebido`** (o `probe` nunca correu) |
| rasto do rtl8169 | `DL_CONF recebido` -> `visivel devind=27 14e4:1687` -> `DL_CONF -> ENXIO (re_seen=0)` |
| `procs` do vigia | 39 processos; o `sh` do netinit (**pid 829**, o do `/tmp/girotron-bounded.829`) **nao esta' la'** |
| `devmand` | morreu as 09:17:18 (`could not open event file /sys/events`); o supervisor falhou `/var/run/girotron-devmand.status.tmp.58: error 22` |
| `girotron-net.log` | ultima escrita 09:17:29 (2m17s antes da sonda), so' o `derrubar ...` |

### 26.2 O ponto do erro (tres camadas)

1. **O `service` morre depressa e sem lancar nada.**  `getpwnam(SERVICE_LOGIN)`
   no `do_config` (`commands/service/parse.c:1082`) devolve NULL e o `service`
   faz `fatal("no passwd file entry for 'service'")` (exit=1) **antes** de
   falar com o RS.  O `getpwnam` abre/le' o `/etc/passwd` e leva o **EINVAL
   transitorio do VFS** ja' documentado no S50 (sec. 15.2:
   `servers/vfs/utility.c: fetch_name()` -> `sys_datacopy_wrapper()` ->
   `vm_vfs_procctl_handlemem()`).  O mesmo EINVAL aparece no
   `/tmp/girotron-bounded.829: error 22` (o subshell do `bounded` a gravar o
   status) e no `stat` do `/service/inet`.  Prova de que e' transitorio: a
   1.a subida do `bcm5762` deu exit=1 e a 2.a, com `-c`, exit=0 um segundo
   depois.
2. **As 3 tentativas do `inet` gastam-se em ~2 s.**  Cada `service` que morre
   no `getpwnam` sai em milissegundos, por isso o laco `tentativa` / `sleep 1`
   esgota os tres `INET-TENTATIVA` ainda dentro da janela do EINVAL ->
   `INET-FALHOU`.  O `candidato_com_repeticao` repete o candidato:
   `derrubar bcm5762` (`service down inet` + `service down bcm5762_0`) e ...
   **o `sh` do netinit (pid 829) desaparece** -- sem uma linha de erro, sem
   correr o trap, sem `124`/`125`: o log para no proprio `derrubar`.  O
   `procs` do vigia (tabela do PM, `watchdog_sample()` do desktop) lista os 39
   processos e nao tem o 829.  A causa provavel e' o **SIGSEGV que o VM manda
   quando nao consegue tratar um pagefault** (`servers/vm/pagefaults.c`,
   `pagefault not handled`); no ensaio qwin-s60 o proprio
   `/var/log/messages` mostra `VM: pagefault: SIGSEGV 5 bad addr 0x0` para
   outro processo.
3. **O lock ficou.**  Sem trap, `/var/run/girotron-net.lock` (o `mkdir`
   atomico) e `/var/run/girotron-net.pid` ficaram para tras.  O
   `net_activate()` do desktop faz
   `if (access("/var/run/girotron-net.lock", F_OK) == 0) return;` -- a partir
   dai' **todos** os `rede`/`inet` (botao INET, modal, `rede` no EOLITA) sao
   recusados sem escrever nada e o estado fica `A-LIGAR driver bcm5762 (2/5)`
   para sempre.  E' exactamente o que o operador viu no `ping` ("inet: ultimo
   resultado do netinit: A-LIGAR driver bcm5762 (2/5)").
4. **Consequencia para o driver.**  Sem `inet` nao ha `DL_CONF` (o inet so' o
   envia quando o DS lhe diz que arrancou um servico com o label `bcm5762_0`
   -- ver `try_driver`), por isso o `bcm5762` nunca chegou ao `probe`: o rasto
   tem so' o `init`.  **O driver nao teve culpa; o ponto do erro e' o `inet`
   nao subir e o lock a ficar preso.**

### 26.3 Correcoes (S60) -- so' `etc/girotron-netinit` (GT-S60)

| o que | onde | porque |
|---|---|---|
| **guardiao do lock**: filho que faz `kill -0 $net_pid` (2 s) e, quando o netinit desaparece sem trap, faz `rmdir` do lock, apaga o pid e publica `A-LIGAR? netinit (pid N) morreu sem terminar; ver ...` | depois dos `trap`, antes dos drivers | o lock preso recusava todos os `rede` (`net_activate()`); agora o proximo `rede` volta a funcionar ~2 s depois de o netinit morrer |
| `try_driver`: **ate' 4 tentativas** de `service up` (1.a sem `-c`, as outras com RSS_COPY, 1 s entre elas); 0/16/124/125 saem logo | `try_driver` | o `service` morre no `getpwnam` (EINVAL) e o driver era dado como falhado sem nunca ter sido lancado |
| `inet_apontar`: **6 tentativas com `sleep 2`** (era 3 com 1 s, ~2 s de janela) e `inet_nosso=1`: um 16 de um inet subido por esta chamada e' sucesso | `inet_apontar` | a janela do EINVAL no HP dura mais de 2 s; e nao se mata um inet que ja' leu o `/etc/inet.conf` novo |
| `mensagens_rede`: mais filtros `-e '/pagefault/p' -e '/VM: /p' -e '/sem memoria/p' -e '/getpwnam/p' -e '/Invalid argument/p'` | `mensagens_rede` | o rasto do EINVAL do VM/VFS passa a aparecer no `derrubar_driver` (no ensaio qwin-s60 ja' saiu `VM: pagefault: SIGSEGV 5 bad addr 0x0`) |

O `bcm5762` (driver), o `system.conf.d/bcm5762` e o resto da imagem ficam
**como no S59**.

### 26.4 Ensaio qwin-s60 no QEMU do Windows (perfil do HP, NIC e1000)

`python _tools/tmp-s60-netdiag.py` + `_tools/tmp-s60/run-qemu.ps1` (serial em
`_tools/tmp-s60/qwin-s60/ser.txt`).  O netinit novo correu em **77 s**
(13:35:23 -> 13:36:40):

```
rede: driver rtl8169 (1/5) ... DL_CONF nao fechou (driver sem placa)
rede: driver bcm5762 (2/5) ... DL_CONF nao fechou (driver sem placa)
rede: driver e1000 (3/5)   ... dhcp ... ip=10.0.2.15
rede: CONFIGURADO ip=10.0.2.15 internet=nao
...
rede: CONFIGURADO ip=10.0.2.15 internet=internet (tardia)
ping gw rc=0   ping publico rc=0   (OK ao fim de 0 x 5 s)
estado: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet
```

e no log: `DL_CONF: o driver bcm5762 respondeu ENXIO (sem placa) em 1s`,
`RESUMO: rtl8169=nao(dl=0) bcm5762=nao(dl=0) e1000=OK`,
`conectividade tardia: 8.8.8.8 respondeu ao fim de 5 s`.  O rasto do bcm5762
tem as 8 linhas completas (`init` + `probe: visivel devind=2 8086:100e` +
`DL_CONF -> ENXIO`).  O filtro novo do `mensagens_rede` mostrou
`VM: pagefault: SIGSEGV 5 bad addr 0x0; err 0x4 nopage read` (o mecanismo que
o S60 suspeita ser o que matou o `sh` do netinit no HP).

### 26.5 Testes

- `_tools/tests/test_girotron_netinit.py`: **30 OK** (2 novos:
  `test_s60_netinit_survives_the_vfs_einval_and_a_stale_lock` e
  `test_s60_guardian_releases_the_lock_after_a_killed_netinit`, que mata um
  netinit real no sandbox e confirma lock/pid/estado); contratos do S50
  actualizados (6 tentativas do inet, laco `up_tent` do driver).
- `test_girotron_s59_bcm5762.py` (19 OK), `test_girotron_s58_rede_pci.py`,
  `test_girotron_net_pci.py` -> 62 OK no conjunto da rede.
- `test_girotron_s60_rede_lock.py` (5 OK: cartao, script da imagem, ensaio,
  diario).
- Suite completa (`python3 -m unittest discover`): **307 testes, 2 falhas** --
  as duas pre-existentes de `test_run_girotron_qemu_image`.
- `_tools/tmp-s57/scan64.py` na RAM-root da S60: `OK: nenhum ELF 64 bits`.

### 26.6 Entregavel S60

`_tools/downloads/girotron-15b-llama2-final-menu7-model.img`, sha256
`09e123073f1543745f6d25aae5e3d05d7114d5dff476082538f8afeb97bf7192`
(396 361 728 B); S59 em `.img.s59-bak` (`8c29a8e7...`).  Dentro da imagem:
`etc/girotron-netinit` 56 288 B sha256
`aa38facbcf2da12d63ee52179301dd9f0912e4f97683e1dfd2e6a6ba072abcac`
(`minix/releasetools/girotron-netinit.sh`), `service/bcm5762` 108 106 B
`7d52b6a3...` e `etc/system.conf.d/bcm5762` 407 B (S59, intactos).  Rebuild:
`python _tools/tmp-s60-img.py --final` (so' substitui o `etc/girotron-netinit`).
Cartao de prova: `_tools/tmp-s60/S60-rede-lock.png` (`_tools/tmp-s60/prova.py`).

### 26.7 Proximo passo no HP

1. Instalar a S60 e correr `rede`.
2. O `girotron-net.log` passa a mostrar `INET-TENTATIVA n/6` (em vez de parar
   em `/3`) e, se o `sh` morrer outra vez, o `ping` mostra
   `A-LIGAR? netinit (pid N) morreu sem terminar` e um `rede` novo ja'
   funciona (o guardiao tirou o lock).
3. Se o `inet` subir com o `bcm5762`, o rasto do driver passa a ter
   `probe: visivel devind=27 14e4:1687` e depois `invariants`/PHY/MAC/link --
   e o `hostaddr` prova o `DL_CONF`.
4. Se continuar a falhar, o `derrubar_driver` passa a trazer as linhas
   `pagefault`/`VM:`/`sem memoria` do `/var/log/messages`: e' o rasto do
   EINVAL do VM que ainda falta explicar (memory/page-cache do HP).

## 27. S61 (2026-12-27): o bcm5762 NUNCA correu no HP -- o `service` saiu com 0
##     e o `bounded` leu um DIRECTORIO como status

### 27.1 A sonda do HP (27-12 11:16..11:18, imagem S60)

`x:/girotron-net.log` (9258 B) e `x:/sonda.md` (11:22:39).  O netinit correu os
5 candidatos e no fim morreu (o trap nao conseguiu tirar o lock):

```
== rede (pos-desktop): Sun Dec 27 11:16:36 GMT 2026 ==
...
a testar /service/bcm5762
up bcm5762: /bin/service up /service/bcm5762 -label bcm5762_0 -args instance=0 -period 5HZ
driver bcm5762: exit=0
service(bcm5762) disse:
"/usr/pkg/etc/system.conf.d/bcm5762", line 1: parse error at ''
/etc/girotron-netinit: cannot create /tmp/girotron-bounded.902: is a directory
comando: /bin/service up /service/bcm5762 ... exit=0
driver=bcm5762 anunciou-se (exit=0)
inet.conf: eth0 bcm5762 0 { default; };
... (3 tentativas do inet) ...
inet ativo com bcm5762 (tentativa 3)
DL_CONF: hostaddr ficou pendurado no NWIOGETHSTAT (sem DL_CONF)
DRIVER-FALHOU driver=bcm5762 (dl falhou, exit=0)
derrubar bcm5762: service down bcm5762_0 exit=0
...
SEM-DRIVER: nenhum driver ethernet passou o DL_CONF
RESUMO: rtl8169=nao(dl=0) bcm5762=nao(dl=0) e1000=nao(dl=0) rtl8139=nao(dl=0) virtio_net=nao(dl=0)
rasto do driver bcm5762 (/var/run/girotron-bcm5762.log):      <- VAZIO
rmdir: permission denied
/etc/girotron-netinit: cannot create /dev/null: is a directory
guardiao: netinit (pid 902) morreu sem trap; lock removido (Sun Dec 27 11:18:44 GMT 2026)
```

O que a sonda mostra (e que muda tudo):

| | |
|---|---|
| rasto do bcm5762 | **VAZIO** (nem `init: comecei`) -- o driver nao correu |
| rasto do PCI (`x:/sonda.md`) | `acl entry=2 label=rtl8169_0`, `e1000_0`, `rtl8139_0`, `virtio_net_0` -- **nao ha' `bcm5762_0`** |
| rasto do rtl8169 | `probe: visivel devind=27 14e4:1687` -> `DL_CONF -> ENXIO` (a placa esta' la', o driver e' que nao e' Realtek) |
| `system.conf.d/inet` | `"/usr/pkg/etc/system.conf.d/inet", line 1: Invalid argument` (o ficheiro nem existe: e' o `fopen` a levar o EINVAL) |
| `/tmp/girotron-bounded.902` | **um DIRECTORIO** (`cannot create ...: is a directory`) |
| `/dev/null` | **um DIRECTORIO** (`cannot create /dev/null: is a directory`) |
| trap de saida | `rmdir: permission denied` + `rm -f` do pid: EACCES |
| `VM:` | 3 x `pagefault: SIGSEGV 131089/131091/163858 bad addr 0x0; err 0x4` |

### 27.2 O ponto do erro

1. **O `service` morre no `config_read` e o `bounded` da' 0.**  O
   `lib/libc/gen/configfile.c` (`read_file`) faz
   `if ((c_fp= fopen(file,"r")) == nil || fstat(...) < 0) { if (errno !=
   ENOENT) { fprintf(stderr, "\"%s\", line 1: %s\n", file, strerror(errno));
   exit(1); } }` -- e o `nextc()` faz `fprintf("\"%s\", line %u: %s\n", ...)`
   quando `getc` falha.  O `service` tenta primeiro
   `/usr/pkg/etc/system.conf.d/<label>` (NAO existe nesta RAM-root), depois
   `/etc/system.conf.d/<label>`: cada `fopen` e' um caminho no VFS e pode
   levar o EINVAL.  Logo o `service` sai **sem lancar nada** -- mas o
   `bounded` deu `exit=0`.
2. **O `bounded` aceitou um directorio como status.**  O
   `/tmp/girotron-bounded.902` era um DIRECTORIO: `[ -s "$bounded_status" ]`
   era verdadeiro (um directorio tem tamanho) e `result=$(cat
   "$bounded_status")` leu o directorio (no MINIX o `read()` de um directorio
   devolve as entradas cruas) -> `result` nao era o exit do filho -> o
   `try_driver` escreveu `driver=bcm5762 anunciou-se (exit=0)`.  O netinit
   apontou o `inet` a um driver que **nao existia** e o `hostaddr` ficou os
   20 s do tecto pendurado no `NWIOGETHSTAT`.
3. **O sistema esta' degradado (o EINVAL do VM/VFS).**  No fim da sonda o
   `/dev/null` era um directorio, o `rmdir`/`rm` do trap davam EACCES e o PCI
   dizia `dispositivos vistos: 0`.  O `guardiao` do S60 (que fez o seu
   trabalho: tirou o lock) escreveu `morreu sem trap` quando o netinit
   **terminou** em SEM-DRIVER e o estado final ja' estava escrito.
4. **O driver do HP nao tem culpa**: o rtl8169 viu `14e4:1687` no `devind=27`
   (o bcm5762 e' que faltava correr).  O bcm5762 (S59) nunca passou do `init`
   em nenhuma sonda porque o `service` nunca o lancou.

### 27.3 Correccoes (GT-S61, so' o `etc/girotron-netinit`)

`minix/releasetools/girotron-netinit.sh` 64 439 B sha256
`aee6fd4b87c82910e4e81493a80f5b5da035bfe94d2d3bbd26ea07778f066afb`.  O driver
`service/bcm5762` (S59), o `system.conf.d/bcm5762` e o resto da imagem ficam
**como estavam**.

1. **`bounded`**: o ficheiro de status passa a ser unico por chamada
   (`/tmp/girotron-bounded.$$.$bounded_seq`, com `bounded_seq=$((bounded_seq +
   1))`) -- um subshell atrasado de uma tentativa anterior (o `bounded` mata o
   `service` com SIGKILL no tecto mas o subshell pode sobreviver) ja' nao
   escreve no status desta -- e so' conta se for um ficheiro **regular** e nao
   vazio (`[ -f "$bounded_status" ] && [ -s "$bounded_status" ]`).  Um
   directorio deixa de ser lido como status: o resultado e' 125 (se o filho
   ja' morreu) ou 124 (tecto), como no S50.
2. **`service_falou_no_log <ficheiro>`**: a saida capturada do `service` com
   `parse error` / `Invalid argument` / `no passwd` / `not found in` /
   `couldn't get stat` / `is a directory` conta como tentativa **falhada**,
   mesmo com `exit=0`: no `try_driver` (`driver $cand: o service disse erro de
   config/VFS; tentativa nao conta` -> `cand_exit=1` -> repete) e no
   `inet_apontar` (`INET-TENTATIVA n/6: o service disse erro de config/VFS`).
   O `inet_apontar` passou a capturar a saida do `service` para
   `/tmp/girotron-inet-svc.$$` e a mostra no log (`service(inet) disse:`).
3. **`driver_tem_rasto <cand>`**: para o `rtl8169` e o `bcm5762` (os que
   escrevem rasto) exige-se a marca `anunciado` no
   `/var/run/girotron-<cand>.log`.  O `preparar_rasto <cand>` passou a
   **truncar** esse rasto (como root, antes do `service up`), para a marca ser
   obrigatoriamente desta tentativa.  O `e1000`, o `rtl8139` e o `virtio_net`
   nao tem rasto: deles nada se exige (o DL_CONF decide).  Quando o `exit` e'
   0/16 mas o rasto nao tem `anunciado`:
   `driver $cand: exit=N mas o rasto nao tem 'anunciado' (nao arrancou);
   repetir`.
4. **`service up ... -config /etc/system.conf.d/<cand>`**: um `fopen` so'.
   Sem isto o `service` tenta `/usr/pkg/etc/system.conf.d/<label>` (NAO existe
   nesta RAM-root) e so' depois o `/etc/system.conf.d/<label>` -- dois
   caminhos no VFS onde o EINVAL pode cair.  So' se usa quando o ficheiro
   existe.
5. **`derrubar_driver`**: traz o rasto do candidato que acabou de derrubar
   (`rasto de <cand> (/var/run/girotron-<cand>.log):` + `tail -n 10`), porque o
   `preparar_rasto` do candidato seguinte o trunca.
6. **guardiao**: le' o estado antes de falar; so' publica `A-LIGAR? netinit
   (pid N) morreu sem terminar` quando o estado ainda e' o `A-LIGAR` do inicio.
   Se o estado ja' e' final (SEM-DRIVER/CONFIGURADO) diz
   `terminou em '<estado>'; o trap nao tirou o lock (VFS?); lock removido`.
7. **`diagnostico_vfs`** (chamada no `SEM-DRIVER`): diz se o `/dev/null` e' um
   dispositivo de caracteres, se o `/tmp` e o `/var/run` sao directorios e
   despeja as linhas de VM/VFS do `/var/log/messages`.  E' a prova de que o
   problema e' do sistema (VFS/mfs degradado) e nao do driver.
8. **`mensagens_rede`**: filtros novos `out of memory`, `bogus endpoint`,
   `handle_memory`, `anon_pagefault`, `ENOMEM` e `VFS` (o `mem_anon.c` do VM
   diz `anon_pagefault: out of memory` e o `do_procctl` diz
   `VM: bogus endpoint VM_PROCCTL` -- nenhum dos dois estava no filtro).

### 27.4 Ensaio qwin-s61 no QEMU do Windows (perfil do HP, NIC e1000)

`python _tools/tmp-s61-netdiag.py` (imagem de ensaio sobre a S61 entregavel:
rc.local com o `rede` ao +90 s) + `_tools/tmp-s61/run-qemu.ps1`, serial em
`_tools/tmp-s61/qwin-s61/ser.txt`.  O netinit correu em **87 s**
(16:02:26 -> 16:03:53):

```
rede: driver rtl8169 (1/5) -> driver rtl8169 activo -> DL_CONF nao fechou
rede: driver bcm5762 (2/5) -> driver bcm5762 activo -> DL_CONF nao fechou
rede: driver e1000 (3/5)   -> dhcp -> ip=10.0.2.15 -> a verificar a internet
rede: CONFIGURADO ip=10.0.2.15 internet=nao
... CONFIGURADO ip=10.0.2.15 internet=internet (tardia)
... ping gw rc=0   ping publico rc=0   (OK ao fim de 0 x 5 s)
estado da rede: CONFIGURADO driver=e1000 ip=10.0.2.15 internet=internet
```

e no log:

```
up rtl8169: /bin/service up /service/rtl8169 -label rtl8169_0 -config /etc/system.conf.d/rtl8169 -args instance=0 -period 5HZ
up bcm5762: /bin/service up /service/bcm5762 -label bcm5762_0 -config /etc/system.conf.d/bcm5762 -args instance=0 -period 5HZ
driver=rtl8169 anunciou-se (exit=0) / driver=bcm5762 anunciou-se (exit=0)
DL_CONF: o driver bcm5762 respondeu ENXIO (sem placa) em 1s
rasto de bcm5762 (/var/run/girotron-bcm5762.log):
  bcm5762: init_buf: 151552 bytes contiguos em 0x26a20000
  bcm5762: init: anunciado (drv.net.<label>)
  bcm5762: probe: visivel devind=2 8086:100e
  bcm5762: DL_CONF -> ENXIO (seen=0)
RESUMO: rtl8169=nao(dl=0) bcm5762=nao(dl=0) e1000=OK
rasto do PCI: acl entry=2 label=rtl8169_0 / label=bcm5762_0 / label=e1000_0
DL_CONF: hostaddr respondeu (52:54:00:12:34:56)
/dev/eth0: Got a DHCP OFFER from 10.0.2.2 ... ACK ... Address set to 10.0.2.15/24
```

O que o ensaio prova: o `-config` com um ficheiro so' funciona (o
`service` le' `/etc/system.conf.d/<cand>` e anuncia o servico), o rasto do
candidato e' truncado e volta a ter `anunciado` desta tentativa (o
`driver_tem_rasto` deixa passar o rtl8169 e o bcm5762), o bcm5762 aparece no
rasto do PCI (`acl entry=2 label=bcm5762_0`, `devind=2`) e o e1000 fecha o
DL_CONF com DHCP + internet.  O QEMU nao emula Broadcom: o `probe` do bcm5762
em silicon real (14e4:1687) continua por provar no HP.

O ensaio foi repetido com a versao final do netinit (com o `diagnostico_vfs`):
netinit 90 s (16:23:11 -> 16:24:41), `RESUMO: rtl8169=nao(dl=0)
bcm5762=nao(dl=0) e1000=OK`, `state CONFIGURADO driver=e1000 ip=10.0.2.15
internet=internet`, `ping gw rc=0`, `ping publico rc=0`.  Evidencia guardada em
`_tools/tmp-s61/qwin-s61/s61-serial.txt` (so' a parte do S61); a imagem de
ensaio e' `_tools/downloads/tmp-s61-netdiag.img` sha256
`aae2e575ef0a2cc3165c835f775d8560b2d1609b84c51b750416d72b997606ea`.

### 27.5 Testes

- `_tools/tests/test_girotron_netinit.py`: **35 OK** (5 novos do S61:
  `test_s61_driver_up_needs_more_than_exit_zero`,
  `test_s61_bounded_ignores_a_directory_as_status`,
  `test_s61_service_falou_no_log_detects_the_hp_output` (comportamento: a
  funcao real contra as saidas do HP),
  `test_s61_guardian_does_not_lie_after_a_finished_netinit` e
  `test_s61_try_driver_rejects_exit_zero_without_the_driver` (comportamento:
  um `service` falso que imprime o `parse error` e sai com 0 -> o `try_driver`
  repete e devolve 1; o mesmo com `anunciado` no rasto -> devolve 0)).
  Contratos do S50/S60 ajustados (`0|16|124|125)` passou a `0|16)` +
  `124|125)`).
- `_tools/tests/test_girotron_s61_rede_driver.py` (6 OK: cartao, script da
  imagem, ensaio no serial, entregavel, diario, netdiag).
- Suite completa: **318 testes, 2 falhas** -- as duas pre-existentes de
  `test_run_girotron_qemu_image` (`test_auto_boot_hcd_flag_selects_the_matching_menu_row`
  e `test_auto_boot_menu_selection_matches_controller_keys`), corrida em tres
  lotes (134 + 142 + 42) porque o `unittest discover` inteiro passa dos 300 s
  desta consola.
- `_tools/tmp-s57/scan64.py` na RAM-root da S61: `VEREDICTO: OK: nenhum ELF 64
  bits na RAM-root`.

### 27.6 Entregavel S61

`_tools/downloads/girotron-15b-llama2-final-menu7-model.img`, 396 361 728 B,
sha256 `0f8450da49a8c83cc28b6f5cbfa60297dafb34dff3f55441f7654d928234e119`
(S60 em `.img.s60-bak`, `09e12307...`).  Dentro da imagem: `etc/girotron-netinit`
64 439 B sha256 `aee6fd4b87c82910e4e81493a80f5b5da035bfe94d2d3bbd26ea07778f066afb`
(= `minix/releasetools/girotron-netinit.sh`), `service/bcm5762` 108 106 B
`7d52b6a3...` e `etc/system.conf.d/bcm5762` 407 B (S59, intactos).  Rebuild:
`python _tools/tmp-s61-img.py --final` (so' substitui o `etc/girotron-netinit`).
Cartao de prova: `_tools/tmp-s61/S61-driver-verificado.png`
(`_tools/tmp-s61/prova.py`).

### 27.7 Proximo passo no HP

1. Instalar a S61 e correr `rede`.
2. O log passa a mostrar `up bcm5762: /bin/service up /service/bcm5762 ...
   -config /etc/system.conf.d/bcm5762 ...`.  Se o `service` voltar a morrer no
   VFS, o log diz `driver bcm5762: o service disse erro de config/VFS;
   tentativa nao conta` e repete (4 vezes); se o rasto continuar vazio, diz
   `driver bcm5762: exit=0 mas o rasto nao tem 'anunciado' (nao arrancou);
   repetir`.
3. Com o driver a correr, o rasto do bcm5762 passa a ter `probe: visivel
   devind=27 14e4:1687`, `invariants`, PHY `0x85803780`, MAC e link; o
   `acl entry=2 label=bcm5762_0` aparece no rasto do PCI e o `hostaddr`
   fecha o `DL_CONF` (`DL_CONF: hostaddr respondeu (...)`).
4. Se os 5 candidatos falharem, o log leva agora `diagnostico VFS`: se o
   `/dev/null` for um DIRECTORIO ou o `/tmp` nao for directorio, o problema e'
   o VFS/mfs degradado (nao o driver) -- e' a linha que diz se vale a pena
   insistir no driver ou atacar o EINVAL do VM/VFS.


