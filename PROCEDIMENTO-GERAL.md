# PROCEDIMENTO-GERAL — regras, soluções e evidências do GiroTron

Documento **único** de procedimento. Vale para todo o projeto (`minix/`,
`_tools/`, documentação). Quando este ficheiro e o código divergem, **este
ficheiro é que está errado ou o código é que tem de ser corrigido** — nunca se
aceita a divergência em silêncio.

Três secções, três perguntas:

| Secção | Pergunta a que responde |
|---|---|
| §1 Regras | "o que é proibido fazer, sempre?" |
| §2 Evidência | "o que conta como prova de que funciona?" |
| §3 Registo | "isto já foi tentado? deu? porquê?" |

---

## §1 Regras invioláveis
documente sempre e leia sempre todos os arquivos antes de rodar:  ponteiros de memória mapeada, protocolo IPC enre o compositor e os apps, flags do compilador clang/gcc do minix.

### R1 — Cada componente grava o seu diagnóstico num ficheiro próprio

Nenhum serviço, driver, servidor ou script escreve o diagnóstico **só** no
terminal. Cada um tem o seu ficheiro em `/var/run/`, com nome estável, porque a
sonda e o painel dependem desses nomes.

| Ficheiro | Quem escreve | O que contém |
|---|---|---|
| `/var/run/girotron-boot.log` | `rc.local` (girotron_x86.rc) | a linha do tempo do arranque |
| `/var/run/girotron-rc-errors.log` | `rc.local` | só stderr do rc (vazio = arranque limpo) |
| `/var/run/girotron-hdc.log` | `usbd` (HCD, xHCI/EHCI/OHCI/UHCI) | inventário PCI, portas, transferências |
| `/var/run/girotron-usb-hid.log` | `usb_hid` | tipo reconhecido, anúncio ao `input`, eventos |
| `/var/run/girotron-usb-dispatch.log` | `libddekit` `usb_server.c` | bind/unbind/registo de URBs |
| `/var/run/girotron-dispatcher` | `usbd` (thread fora da dispatcher) | `rx/notify/msgs` |
| `/var/run/girotron-rawprobe.log` | `girotron_rawprobe_rc.sh` | sonda de leitura crua do disco |
| `/var/run/girotron-desktop.log` | `rc.local` (stdout/stderr do desktop) | arranque da interface, erros do desktop |
| `/var/run/girotron-hdaudio.status` | driver `/service/hdaudio` (`hda_status()`) | veredicto do áudio: `ativo:` / `PARCIAL:` / `ERRO:` com PCI, codec, DAC, pin, stream |
| `/var/run/girotron-som.status` | desktop (`som_status_store()`) | veredicto do desktop sobre `/dev/audio` (a linha `SOM:` do painel) |
| `*.status` | `rc.local` (`write_component_status`) | estado por componente (pci, at_wini, usb, ...) |

### R2 — O terminal é **eco**, nunca requisito

`/dev/tty00` e `/dev/console` podem não ter leitor (VBE ativo), encher o buffer,
ou recusar a escrita com `errno 5 (EIO)` — é o caso documentado neste hardware.
Por isso:

* o ficheiro é escrito **primeiro** e o eco depois;
* o eco é **opcional**, não tem de ter sucesso e não pode ser pré-condição de
  nada;
* no `rc`, o eco passa por `terminal_echo`, que escreve em **segundo plano**
  (`&`), se desliga ao fim de 400 linhas e nunca espera;
* **nenhum driver abre `/dev/tty00`**. `usbd`, `usb_hid` e `libddekit` foram
  migrados para ficheiro (ver §3 F1/F2).

**As duas únicas exceções, e porquê:**

1. `console=tty00` no **multiboot** (`Build-GiroTron-15b-UsbDrivers-Image.sh`,
   `patch` do boot) — é o console do **kernel**, não é log do projeto. Não se
   mexe: sem ele o kernel não tem onde escrever o pânico.
2. `/usr/bin/girotron --vga-ui </dev/tty00 >/dev/tty00` — aqui o terminal **é**
   a interface de texto (lê teclado e desenha). O diagnóstico continua a ir
   para `girotron-boot.log`; o `--desktop` (interface gráfica) escreve em
   `girotron-desktop.log`.

### R3 — Nada bloqueia. Nunca.

Esta é a regra que mais vezes foi violada e a que causa os sintomas mais
confusos ("o sistema ficou parado", "a interface não abre").

* Todo o `open`/`write`/`read` num dispositivo que pode não ter leitor é
  `O_NONBLOCK` **ou** não é feito.
* Todo o `wait`/`sleep`/espera por hardware tem **timeout finito** e um caminho
  de saída que regista o que faltou.
* O desktop escreve o **primeiro frame** sem esperar por input, relógio, HDC ou
  USB (`/var/run/girotron.desktop.ready`).
* Um serviço que não consegue arrancar **não pode** impedir os outros: se o
  `usbd` falha, o `rc` segue e diz no log o que ficou por fazer.
* Um controlador **forçado** por opção de boot nunca pode fazer o serviço falhar
  por não ver dispositivos (ver §3 F3): fica vivo e espera o hot-plug.

### R4 — Um facto, uma fonte de verdade

Não se duplica estado por sítios que podem divergir. O estado de um componente
está no seu `*.status`/`*.log`; o resto **lê**, não replica. Se dois sítios
discordam, o log do produtor ganha e o outro é corrigido.

### R5 — Nenhum `.cfg` do devmand leva comentários

O lexer do devmand (`usb_scan.l`) **não tem regra de comentário**: os `#` são
lidos como tokens, os nomes de driver casam dentro do texto do comentário e o
ficheiro inteiro é rejeitado com `parsing error`. Um `.cfg` com um `#` mata
**todos** os drivers declarados nesse ficheiro, sem aviso visível. A explicação
fica no código e neste documento; no `.cfg` só entradas.

### R6 — Mudanças de comportamento exigem evidência de arranque

Antes de publicar uma imagem: `sonda.txt` de um arranque real a provar a
mudança (§2). "Compila" não é prova de que funciona; "arranca" não é prova de
que o dispositivo aparece.

### R7 — O inet **nunca** arranca no boot nem automaticamente

Decisão do operador em 2026-12-02, depois de a imagem `uiQ` não arrancar com um
arranque automático da rede no primeiro frame: o `inet` (e o `lwip`, o `dhcpd`,
o `ai_netd`) só sobe a **pedido explícito**.

* Caminhos permitidos, todos manuais: comando `inet` (ou `rede`) no terminal,
  botão **ATIVAR INET** no modal de drivers (`CTRL+ALT+U`) e o modal
  **CONFIGURAR INTERNET** (`CTRL+ALT+N`).
* O `rc` limita-se a não subir a rede (`: # GiroTron manual inet`) e o desktop
  **não** tem nenhuma chamada a `net_activate()` no arranque. Um `grep` por
  `net_activate()` tem de mostrar só os três caminhos manuais acima.
* O `ping` **reporta** que o arranque automático está desativado por política
  (`rede: arranque automatico do inet DESATIVADO por politica`), para não se
  confundir "rede desligada" com "rede avariada".
* Este mecanismo esteve ligado uma vez (uiQ) e voltou a ser
  **removido**: não reintroduzir "só para testar". Há um registo do "CPU reset"
  do inet durante o arranque em rondas anteriores (ui8/ui9/ui13).

### R8 — Uma linhagem de imagem por categoria

[`limites.md`](./limites.md) identifica a imagem vigente, a SHA-256, as provas
e os limites atuais. A base binária das próximas alterações é R46; imagens
uiT/uiU/uiV, `mm*` e r1–r45 são históricas. Não copiar delas `mod06_memory`,
kernel ou outros módulos binários para a linha atual. Alterações devem partir
do código/patches, gerar uma imagem nova e registrar a linhagem completa.

O wrapper `_tools/Build-GiroTron-15b-SYS-AI-v13-Safe-XHCI.sh` ainda aponta para
uiW. Não o executar para gerar a próxima imagem sem antes atualizar e conferir
a entrada para R46 e o hash exato. Preservar `BOOT.CFG` byte a byte; não
reconstruir menu, opções HCI ou helper key com dados de outra linhagem.

### R9 — Evidência pertence à imagem testada

Um resultado de teste ou de hardware de uma ui antiga não comprova o mesmo
comportamento na R46. Nome da imagem, configuração, log e hash devem acompanhar
cada conclusão. Relatórios antigos são arquivo histórico, não manifesto de
módulos da imagem vigente.

### R10 — Nenhum diagnóstico no caminho de cada transferência/evento

Um rasto (ou qualquer `write()`/ficheiro) que corra **por transferência** é um
laço escondido: o `hcd.c` chama `setup_device()` a **cada** URB e os endpoints de
interrupção do teclado/rato são servidos a cada 10 ms. Com um rasto por chamada,
`/var/run/girotron-hdc.log` (32 KB) enchia e era truncado de poucos em poucos
segundos e o `usbd` passava o tempo a escrever o registo em vez de servir os
URBs — foi a causa da lentidão da interface desde o arranque (§3 `S11`).

* rasto de preparação de endpoint: **uma vez por par (endereço, endpoint)**
  (`ohci_setup_device`/`ehci_setup_device`, tabela `*_TRACED_PAIRS`);
* rasto de transferência periódica: **limitado** (contador, como
  `interrupt_completions < 8u`);
* escrita de diagnóstico: **uma** `write()` por linha (`usbd_diag_write`),
  nunca três (prefixo + texto + `\n`);
* e nenhuma janela do desktop faz *polling* de fundo: o **Gerenciador de
  Status** lê **uma vez ao abrir** e volta a ler **só com F5**; os registos de
  arranque (`refresh_storage_diagnostics`, até 64 KB de 9 ficheiros) só são
  lidos com a janela "Persistencia HDC" aberta;
* **a sonda do console também é só leitura**: `sonda` não abre nada em `O_RDWR`
  nem manda `DIOCFLUSH`; a prova de escrita é pedida (`sonda` + `escrita`), a
  contagem de livres/usados só é pedida abaixo de `SONDA_COUNT_LIMIT_CLUSTERS`
  (ler o `$Bitmap`/FAT inteiro em pedidos de 4 KB põe o disco a ler e, como o
  VFS serve um pedido de cada vez, o ciclo do desktop espera), e o filho leva
  `alarm(SONDA_CHILD_MAX_SECONDS)` — ao prazo publica-se o parcial, nunca fica
  pendurado (§3 `S13`).

---

## §2 O que conta como evidência

Uma afirmação só entra na §3 se tiver **uma** destas provas:

1. **Linha de log** com o marcador exato (copiada, não parafraseada) e o
   ficheiro onde está.
2. **Ficheiro de estado** com o conteúdo (`cat`), não a lembrança dele.
3. **SHA-256 + tamanho** da imagem e a linha `BUILD_*_EXIT=0` do build.
4. **Sonda** (`sonda.txt`) com as duas amostras (arranque e +12 s).

Não contam como prova: "deve funcionar", "já estava assim", "o código parece
certo", um teste que não foi corrido, ou uma conclusão tirada de uma sonda
truncada. Se a evidência é ambígua, escreve-se **ambígua** na §3 e repete-se.

---

## §3 Registo (append-only)

Regras do registo:

* **nunca apagar** uma entrada; corrigir com uma entrada nova que a referencia;
* cada entrada tem ID (`S<n>` solução, `F<n>` falha), data, ronda e evidência;
* `S` = deu certo e está no código; `F` = tentado, não deu, **não repetir**.

### Soluções que funcionaram

| ID | Data | O que | Evidência |
|---|---|---|---|
| `S1` | 2026-11-27 | Diagnóstico por **ficheiro primeiro**, terminal como eco em segundo plano | `usbd` deixou de parar em `after usbd_init`; `girotron-hdc.log` com a última linha sempre escrita |
| `S2` | 2026-11-28 | `.cfg` do devmand **sem comentários** | deixaram de aparecer 3 `parsing error`; `usb_hid_any` passou a casar |
| `S3` | 2026-11-28 | Raiz comprimida com **zlib** (`GIROTRON_IMGRD_COMPRESSED=1`) | `Compressed root image: 84351786 bytes` (de 335544320); imagem 177,0 MB em vez de 521 MB |
| `S4` | 2026-11-28 | Um log por componente (`-hdc.log`, `-usb-hid.log`, `-usb-dispatch.log`) | a sonda mostra a cadeia toda sem misturar produtores |
| `S5` | 2026-11-28 | Modal de drivers com `portas/disp` + contagem de erros de `.cfg` | `ports/devices 5/0` posto à vista em vez de se culpar o driver |
| `S6` | 2026-11-29 | Controlador forçado fica **vivo** com 0 dispositivos | `forced and active with no device yet; it stays up so a device plugged later is enumerated` |
| `S7` | 2026-11-29 | Nenhum driver abre `/dev/tty00` (só ficheiro) | `mm30`: `service/usbd tty00=0`, `service/usb_hid tty00=0`, `libddekit dispatch file -> 1`, `rawprobe tty00=0` |
| `S8` | 2026-11-29 | stdout/stderr do desktop em `girotron-desktop.log` (era `>/dev/tty00 2>&1`) | `rc: desktop log -> 1`; a interface arranca sem depender de leitor no terminal |
| `S9` | 2026-11-29 | `apply-girotron-minix-patches.sh` reconhece a forma nova do rasto | `Already applied with subsequent edits: minix-3.3.0-usbd-trace-stdio.patch` (antes: `patch does not apply`) |
| `S10` | 2026-11-29 | **xHCI: TRB pendente não duplicado** (`ep_busy`) + **conclusão fora de turno guardada** (`ep_done`) — **REVERTIDA em mm33** (ver `F14`); o `xhci.c` voltou ao estado do mm30 | não resolveu a causa do travamento; o mm31 ainda partiu o rato (`F13`) |
| `S11` | 2026-11-29 | **Espera de transferência com SONO nos três HCD** (`ehci`, `ohci`, `xhci`): 32 voltas com `ddekit_thread_schedule()`, depois `ddekit_thread_msleep(1)` | `mm33`: `ehci spins=1 ohci spins=1 xhci spins=1`; o `usbd` deixa de girar a 100% num URB de interrupção sem dados |
| `S12` | 2026-12-17 | **Fim do rasto por transferência**: `ohci_setup_device`/`ehci_setup_device` anotam só a **primeira** preparação de cada par (endereço, endpoint) e `usbd_diag_write` faz **uma** `write()` por linha. No desktop, o Gerenciador de Status passou a ler **uma vez ao abrir + F5** (deixou de refazer `fork`+`/bin/sh` em ciclo) e os registos de arranque só são lidos com a janela "Persistencia HDC" aberta | sonda do HP de 2026-12-17 15:29: `girotron-hdc.log` com **`ha 0s`** e o fim do ficheiro sempre `USBD-TRACE: OHCI: setup device/endpoint 1/1`/`2/1`; imagem nova `fc0e70ae…` (desktop `aea56a7f…`, `usbd` `6af521c5…`), boot no QEMU com interface e ciclo a ~20 Hz (ver §8.12 do inventário) |
| `S13` | 2026-12-17 | **Sonda do console só leitura**: `sonda` deixa de abrir `O_RDWR`/`DIOCFLUSH`/`gntfs_mount_rw` (prova de escrita só com `sonda` + `escrita`), a contagem de livres/usados só abaixo de `SONDA_COUNT_LIMIT_CLUSTERS` (não lê o `$Bitmap`/FAT inteiro) e o filho leva `alarm(SONDA_CHILD_MAX_SECONDS)` com publicação PARCIAL | imagem `d1cb8c04…` (desktop `001c542d…`), 52 testes da sonda (4 novos) e `tmp-sonda-qemu.sh` com o relógio da barra a andar; no despejo de RAM `setup device/endpoint` 1× por par e 0 truncagens (ver §8.13 do inventário) |
| `S14` | 2026-12-18 | **Sonda como binario independente `/usr/bin/sonda`** (`minix/commands/girotron_sonda`): so' le `/var/run` (linhas regulares, `O_RDONLY|O_NONBLOCK`, FIFO so' por `stat`), copia pelo fim para `girotron-clipboard.txt` (tmp+rename) e imprime um excerto de 900 B. O console passa a fazer `fork`+`execl("/usr/bin/sonda")` com a saida no ficheiro do slot e recolha por `waitpid(WNOHANG)`; o Gerenciador de Status grava `/var/run/girotron-status.log` (`status_log_write`), que a sonda copia | imagem `girotron-15b-llama2-final-menu7-model.img` `1e79d232…` (`sonda` `a7f33543…` 204686 B, `girotron` `e3699e65…` 720987 B, `usbd` `6af521c5…`, `rc.local` da base `10bf8f89…`); 69 testes OK; `Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`; QEMU perfil HP (`tmp-qemu-sonda-run.sh`): relogio da barra a andar, dock->Terminal->`sonda` por HMP `sendkey`, RAM com `SONDA GIROTRON  Fri Dec 18 14:32:34 2026` e `== FIM DA SONDA (so' registos de /var/run; …)` (ver §8.14 do inventario) |
| `S15` | 2026-12-18 | **Eolita: rotulo "Buscar" + borda de foco no campo de pesquisa (tecla `g`) + `EOLITE_HINTS_GAP`=40** (o contentor de unidades acaba acima das teclas do fundo) e **estados iniciais de som/rede/IA publicados pelo desktop** (`status_publish_once`/`idle_status_publish`, `O_EXCL`, sem arrancar servico nenhum, a sonda fica intocada) | imagem `girotron-15b-llama2-final-menu7-model.img` `59f247c3…` (`girotron` `774db518…` 721124 B; `sonda` `a7f33543…`, `usbd` `6af521c5…`, `rc.local` `10bf8f89…` inalterados); 82 testes OK (9 novos em `test_girotron_eolita_ui.py`, uiG alinhado ao netinit sem `-label`); Verify OK (0 FALHOU); QEMU perfil HP: `el-105.png` (Eolita com "Buscar"), `el-110.png` (borda azul com `g`), `el-152.png` (sonda); RAM: `som ativo`, `net off [desativado (a pedido: icone de rede / netinit)]`, `ia off [desativado (falta /etc/girotron-ai-kernel-test)]`. `girotron-usb.request` e `girotron-pci.lock` continuam ausentes: sao transitorios do `rc.local` (FIFO consumido + `rm -f`; `mkdir`/`rmdir` do lock) — nao e' avaria (ver §8.15 do inventario) |
| `S16` | 2026-12-18 | **Eolita: contentores alinhados + flush de framebuffer diferencial + vigia do ciclo**. (1) `EOLITE_TOP_DROP_PCT`=5 e `eolite_goto_top()`/`eolite_sources_bottom()`: o contentor de unidades e o de ficheiros passam a começar no mesmo `y` (abaixo do "Buscar") e a acabar no mesmo `y` (acima das teclas do fundo); `eolite_list_rows()` e' a unica conta, usada pelo desenho e pelo clique. (2) `flush_framebuffer()` deixou de escrever os 3 MiB do ecra inteiro em cada frame: `write_framebuffer_rows()` compara linha a linha com o buffer anterior (`memcmp`, 16bpp converte para `converted[]` e compara) e so' escreve os blocos de linhas mudados. (3) **Vigia**: `/var/run/girotron-cpu.status` + linha `vigia:` no registo de arranque a cada 10 s — iteracoes/s, `loop_max_ms`, `draw_max_ms`, `draw_media_ms`, `cpu_self` (`times()`), processos em R + lista (`getsysinfo(PM_PROC_NR, SI_PROC_TAB)`) e perfil por seccao do ciclo (`secoes(ms/s): input produto relogio usb console jobs draw outros`). A amostra e' por **tempo** dentro de `watchdog_note_iteration()` (nao depende de `desktop_idle_tick`, que deixou de a chamar) | imagem `girotron-15b-llama2-final-menu7-model.img` 396361728 B `7ce2217f7630062b67f6afa00dc896b6d8602692a138474512ebc63cdfcd2445` (`girotron` `e84aad75a7220c7f9f8623dd3d6ba59feec54d7826379e437b4623a6c0bd7a79` 726499 B; `sonda` `a7f33543…`, `usbd` `6af521c5…`, `rc.local` `10bf8f89…` inalterados); 92 testes OK (`test_second_sample_is_time_driven` e `test_iteration_hook_runs_before_the_sections` novos em `test_girotron_eolita_ui.py`); `Verify-GiroTron-Final-Image.sh downloads/…img` -> `VERIFICACAO: OK`; QEMU perfil HP: `diag-g2.png` = Eolita aberto com os dois contentores a acabar em `y+590` (acima das teclas) e abaixo do "Buscar"; RAM (imagem nova): `iteracoes/s=19 loop_max_ms=1150 loop_lentas=5 draw_max_ms=133 draw_media_ms=34 cpu_self=6% processos=42 amostras=11`, `secoes(ms/s): input=0 produto=0 relogio=0 usb=0 console=0 jobs=0 draw=66 outros=0` (e `draw=100` na amostra seguinte), `em R: pid 817 makewhatis (1 de 11 amostras)` + os servicos de sistema (vfs/rs/memory/sched/tty, 11 de 11 — flags de sistema). Antes do flush diferencial o mesmo vigia dava `draw_max_ms=58266` e media ~2,5 s/frame (ver §8.16 do inventario) |
| `S17` | 2026-12-18 | **Regeracao da imagem** (pedido do operador: "crie a imagem com as correcoes"), sem alteracoes de codigo — mesmo caminho `tmp-build-eolita.sh` → `tmp-build-all.sh` | imagem `girotron-15b-llama2-final-menu7-model.img` 396361728 B `1c2148cd7b34ee4c8dd72c732e742c247969103e38254f6f22a9d0ad573b602d`; `usr/bin/girotron` **identico** `e84aad75a7220c7f9f8623dd3d6ba59feec54d7826379e437b4623a6c0bd7a79` 726499 B (build reprodutivel), `sonda` `a7f33543…`, `usbd` `6af521c5…`, `rc.local` `10bf8f89…` da base; `tmp-verify-loop.sh` -> RAM-root com `e84aad75…`; `Verify-GiroTron-Final-Image.sh` -> `VERIFICACAO: OK`; QEMU perfil HP: `diag-i1.png` (interface a arrancar, relogio 21:44:42), `diag-j1..j3.png` (TAB no dock A->E), `diag-j5.png` (**Eolita aberto** com "Buscar" e os dois contentores alinhados, acabados em y≈590 acima das teclas) |
| `S18` | 2026-12-18 | **Teclado/rato instaveis (sonda-1.md)**: (1) `girotron-netinit.sh` deixa de fazer `service refresh pci` — era o que fazia o devmand perder `/sys/events` (`bailing out`) e o cleanup parar `usb_keyboard5`/`usb_mouse2`; sem `/proc/pci` os drivers sao tentados directamente e a espera pelo inventario so' corre com `[ -r /proc/pci ]` (5 voltas em vez de 20). (2) `girotron_desktop.c`: `desktop_tick_wait()` (pause ate' ao `alarm(1)`, 1 s) saiu — o ciclo usa `usleep(50 ms)`+`desktop_idle_tick()` nos dois sitios (sem descritores e leitura vazia) e, depois da abertura tardia do kbdmux/mousemux, arranca o leitor em pipe (`start_input_reader()`), voltando aos 20 Hz. (3) Teto de desenho `DESKTOP_DRAW_MIN_MS`=100 (`desktop_draw_due()`): cada frame custa ~28 ms e o desktop chegava a 23 frames/s (`cpu_self=68%`). (4) `som_activate`: laco do `/proc/pci` de 20 para 3 voltas (sem `grep`). (5) `girotron-devmand-run.sh` do projecto (instalado por `Make-Llama2Image.sh`): `write_status` por tmp+rename e remocao do directorio que aparecia em `/var/run/girotron-devmand.status`. (6) A sonda copia `VIGIA DO CICLO (girotron-cpu.status)` | imagem `girotron-15b-llama2-final-menu7-model.img` 396361728 B `5be20e091ef04af91ff829d1d3a08bf55aa34f4967fc9310a3cb45d85f329592` (`girotron` `fb1c704f…` 726337 B, `sonda` `912e57af…` 204750 B, `etc/girotron-netinit` `9ce1d122…` 17934 B, `etc/girotron-devmand-run` `a6ca4925…` 1716 B, `rc.local` `10bf8f89…` da base); 75 testes OK em `test_girotron_sonda` (6 novos; suite completa 186 com as 6 falhas antigas de `test_girotron_net_pci`/`test_run_girotron_qemu_image`); `Verify-GiroTron-Final-Image.sh downloads/…model.img` -> `VERIFICACAO: OK`; QEMU perfil HP (`tmp-qemu-check2.sh`): `diag-m1.png`/`diag-m2.png` = interface com dock e icones; RAM: `vigia: iteracoes/s=16 loop_max_ms=133 loop_lentas=0 draw_media_ms=34 cpu_self=6%` e `iteracoes/s=12 loop_max_ms=166 loop_lentas=0 draw_media_ms=38 cpu_self=18%` (antes `iter/s=1 loop_lentas=4`, `cpu_self=68%`); registo: `entrada: leitor em pipe (filho) arrancado depois da abertura tardia; ciclo a 20 Hz`; sem `sys/events bailing out` real |
| `S19` | 2026-12-18 | **Lentidao ao abrir o Eolita (rasto novo `draw lento:` e `diag:`)**: (1) `draw_desktop()` fazia IPC ao VFS (`refresh_usb_hid_status()` = `stat()`+leitura do log do usb_hid, e dois `access()` dos indicadores USB/NET) -- com o VFS ocupado o frame esperava 5,6 a 31,6 s (medido: `desenho=5583..31600 ms`, `flush=16..250 ms`, `blocos=1..4`); `refresh_usb_hid_status()` e `refresh_started_indicators()` passaram para a seccao "usb" do ciclo, antes de desenhar. (2) `eolite_refresh()` chamava `eolite_scan_sources()` e, com `eolite_diag_autorun` a 1, relancava o filho da sonda a cada atualizacao: criada `eolite_scan_sources_list()` (sem sonda) usada pelo refresh; a sonda pede-se no arranque, ao abrir e no F5. (3) O censo de `/dev` fazia 551 `stat()` por sonda (`diag: censo /dev 100-416 ms`): `eolite_diag_dev_is_block()` classifica pelo nome (`cNdM*`, `usb_disk*`) -> `censo 0-16 ms`, `diag: total 50-133 ms`. (4) Rasto novo: `diag: ...` (fases da sonda) e `draw lento: total/desenho/flush/blocos/frame` (>=1 s). Drivers de disco NAO mexidos: `ahci`/`at_wini` nunca aparecem `em R` no vigia | imagem `girotron-15b-llama2-final-menu7-model.img` 396361728 B `3b51476a406afb410c60a4674a545b34839045ff4a9bfbfa139ec991f3b77906` (`usr/bin/girotron` 730574 B `f2e19c8f11bec4b5fe222d02314e4ae825799dd18f585a69cac2c6f27925bde4`); testes: 23 OK em `test_girotron_eolita_ui` (classe nova `EolitaRefreshAndDrawCost`, 4 testes), 75 OK em `test_girotron_sonda`, 4 OK em `test_girotron_uiG_regressions`; `Verify-GiroTron-Final-Image.sh downloads/…model.img` -> `VERIFICACAO: OK`; QEMU perfil HP: `diag-r1.png` (Eolita aberto com RAM-disk /, Ambiente de trabalho e HD c0d0p3, listagem de /), despejo com `diag: total 133 ms`/`50 ms` e `desenho=5583 ms flush=66 ms blocos=4`; notas e armadilha do pmemsave (§8.18 do inventario) |
| `S20` | 2026-12-19 | **Lote cosmetico pedido pelo operador**: (1) som de arranque removido (`player_startup_sound()`, `startup_sound_done` e as duas chamadas; o audio so' abre `/dev/audio` a pedido). (2) Visor de texto do Eolita recortado pelo contentor (`text_bottom = TITLE + eolite_sources_bottom() - 6`, `rows_visible`, `text_cols`) e rolavel: `eolite_text_row` + `eolite_text_scroll()`, setas = 1 linha, `PgUp/PgDn` = 1 ecra, `HOME/END`, titulo com `linha N de M`. (3) Visor de imagem no Eolita: `eolite_image_is_name()`/`eolite_image_load()` + descodificadores proprios PNG (via `ginflate_raw` de `girotron_inflate.c`), GIF (LZW, 1.o fotograma) e BMP 24/32 bits, desenhados por `eolite_draw_image()` com proporcao (cache unica, max. 2 M pixeis); **JPEG ainda sem descodificador** (aviso em vez de binario). (4) Shell estilo `cmd`: `draw_shell()` desenha o scrollback de cima para baixo e o prompt `$` na linha seguinte ao texto (`prompt_row = drawn`), so' sobe quando o painel enche; `PgUp/PgDn` rolam uma pagina limitada ao historico | imagem `girotron-15b-llama2-final-menu7-model.img` 396361728 B `ee938f71f1bbedd46d77fa8581008c649fed77e29eb9f3cf23ebedc2c90dd08c` (`usr/bin/girotron` 739145 B `98a5856f2fb89c3360866ac358ccdc80aae95195fc9dce14e55c18ab00b7438c`); testes: 29 OK em `test_girotron_eolita_ui` (classe nova `EolitaBatch20261219`, 6 testes), 75 OK em `test_girotron_sonda`, 4 OK em `test_girotron_uiG_regressions` (`PYTHONUTF8=1`); `Verify-GiroTron-Final-Image.sh downloads/…model.img` -> `VERIFICACAO: OK`; QEMU perfil HP sem despejo (`tmp-qemu-eolita-s20.sh`, `tmp-qemu-eolita-s20b.sh`): `s20-1.png` (interface completa: BEM-VINDO AO GIROTRON, icone `[dir] sons`, dock L G A E M P, relogio 19-12-2026 16:35:15, K/M/USB/NET, VBE 1024x768) e `s20k-4.png`; teclas por HMP/QMP nao abriram o dock (so' rato); `sim_key`/`helper_key` nao existem no repositorio (pendente); EHCI testado em `tmp-qemu-eolita-ehci.sh` (`-device ich9-usb-ehci1` + `usb-kbd`/`usb-mouse` na `bus=ehci1.0`) e **revertido**: o usbd so' faz `USBD-TRACE: EHCI: setup device/endpoint 0/0` + `EHCI: control request 6 type 0x80 length 18`, `usb_hid ainda sem log (nenhum driver HID lancado)`, `rato USB nos: nenhum; mousemux=presente`, cursor parado em `s20c-1/2/3.png`; o perfil HP fica so' OHCI (§8.19 do inventario) |


### Tentativas que falharam (não repetir)

| ID | Data | O que se tentou | Porque falhou | Em vez disso |
|---|---|---|---|---|
| `F1` | 2026-11-27 | Escrever o rasto no `/dev/tty00` **antes** do ficheiro | com VBE ativo ninguém lê o terminal; o buffer encheu e o `usbd` ficou preso **dentro do próprio rasto** | ficheiro primeiro, terminal nunca (R1/R2) |
| `F2` | 2026-11-27 | `open("/dev/tty00")` bloqueante no `libddekit` | travava a dispatcher do USB a cada linha | ficheiro (`girotron-usb-dispatch.log`) |
| `F3` | 2026-11-28 | Exigir dispositivos ao controlador **forçado** | `Initializing HCDs, failed` → `usbd` morto, sem URBs nem enumeração; o rato nunca aparecia | `require_devices=0` no forçado (S6) |
| `F4` | 2026-11-28 | Despejar o log do `usb_hid` para o terminal durante o arranque | o serial parava em `scanning USB disks` | só um resumo de contagens no `boot.log`; texto em `-usb-hid.log` |
| `F5` | 2026-11-28 | Um único controlador por arranque | teclado/rato (OHCI) e pendrive (EHCI) nunca conviviam | máscara de controladores (`ehci+ohci`) |
| `F6` | 2026-11-28 | `GIROTRON_IMGRD_COMPRESSED=0` para simplificar o build | imagem de 521 MB (o dobro do necessário) | manter o default zlib (`=1`) |
| `F7` | 2026-11-27 | Interpretar `sonda.txt` truncada como diagnóstico completo | levou a duas conclusões erradas seguidas | §2: sonda completa com as duas amostras |
| `F8` | 2026-11-29 | Alterar o `usbd.c` sem atualizar a deteção do patch `usbd-trace-stdio` | `error: patch failed: usbd.c:35` → build parado antes de compilar | acrescentar a marca nova (`usbd_diag_append(prefix, stage);`) ao `is_patch_applied` (S9) |
| `F9` | 2026-11-29 | Manter **um** buffer DMA (`controller->data_memory`) para todos os endpoints do xHCI | com teclado e rato ao mesmo tempo o relatório de um sobrescreve o do outro; a tecla só "aparecia" quando o rato se mexia (sonda de 2026-11-29) | buffer por endpoint (`slot->ep_buffer[dci]`) — S10 |
| `F10` | 2026-11-29 | Enfileirar um TRB novo por cada URB interrupt que expira | num teclado parado expira a cada 30 ms → dezenas de TRBs órfãos a consumir as teclas; o evento do endpoint ficava "fora de turno" e era descartado | `ep_busy`: reutilizar o TRB pendente (S10) |
| `F11` | 2026-11-29 | Descartar eventos de transferência de outro `slot/dci` | era o caminho normal com dois dispositivos e significava perder o dado em silêncio | guardar em `ep_done[dci]` e entregar no URB seguinte (S10) |
| `F12` | 2026-11-29 | Acordar `controller->driver.active_device` no timeout | com dois dispositivos, `active_device` é o último configurado: o evento acordava o dispositivo errado | usar `controller->transfer_device` (S10) |
| `F13` | 2026-11-29 | **Dar um buffer DMA próprio a cada endpoint** (mm31) | partiu o rato nas portas azuis: o `usb_hid` mata a instância com relatório curto (`short boot-keyboard report` → `return -1`) e o caminho do rato deixou de ser o do mm30 | manter o buffer global do mm30 (revertido; ver `F14` para a causa real) |
| `F14` | 2026-11-29 | **Espera ativa nas transferências** (`ddekit_thread_schedule()` em ciclo, sem dormir) nos três HCD | num URB de interrupção sem dados (teclado/rato parado, expira a cada 30 ms) o `usbd` gira a 100% numa thread de prioridade alta; a dispatcher deixa de correr e **teclado e rato travam 5–6 s após o arranque, em qualquer controlador**. É também por isto que o menu EHCI "parecia bom": ali não havia dispositivos enumerados, logo zero URBs e zero espera ativa | dormir 1 ms por volta a partir das 32 primeiras (`S11`) |
| `F15` | 2026-12-18 | Conduzir o dock do Eolita por `QMP input-send-event` (setas `right`) | o `meta_l` e o TAB chegaram, mas 6x `right` nao mudaram a letra do submenu (fica em G); o mesmo QEMU com `HMP sendkey right` muda G->A->E->M->P->S->T como esperado | no QEMU sem janela usar **HMP `sendkey`** (`_tools/tmp-hmp.py`), 2-3 s entre teclas (TCG lento); o QMP fica para `screendump`/`pmemsave` (`_tools/tmp-scrdump.py`, `_tools/tmp-dump-ram.py`) |

### Em aberto (com o que falta para fechar)

| ID | Aberto | O que falta |
|---|---|---|
| `A1` | Rato USB (`usb_hid` → `input` → `mousemux`) | arranque com `usbd` vivo **e** dispositivo enumerado; ler `girotron-usb-hid.log` |
| `A2` | Intermitência do teclado com EHCI+OHCI | separar a regressão (fechada em S6) da emulação USB legacy do SMM no OHCI |
| `A3` | xHCI sem transferências nas portas azuis | a sonda mostra `ccs=0` em todas as portas: não há dispositivo lá; falta um teste com um dispositivo ligado às azuis |
| `A4` | `devmand-debug.log` sempre vazio | o devmand não escreve nada apesar de `--verbose=1`; sem ele não se vê o lançamento do `usb_hid` |
| `A5` | Teclado USB só entrega teclas quando o rato se mexe (porta azul) | `mm33`: menu **5 (xHCI)** com teclado e rato nas azuis. Se o travamento a 5–6 s desaparecer (`F14`), falta ver se a intermitência do teclado continua; o `girotron-hdc.log` diz onde pára |
| `A7` | Travamento de teclado e rato 5–6 s após o arranque, em **todos** os controladores | `mm33` (espera com sono, `S11`). Evidência a recolher: se o teclado e o rato continuam vivos depois de 1 minuto, `F14` está fechada |
| `A6` | Menu 4 (EHCI+OHCI) não vê teclado/rato USB | o HP tem **três** controladores USB 2.0 (`0.18.0/0.18.2`, `0.19.0/0.19.2`, `0.20.5`) e o usbd forçado só inicializa o `0.18`; além disso o `reset timed out` do EHCI (`PORTSC=0x1401` com `PR=1`) não é explicado. Falta decidir se o EHCI forçado deve tentar os três |

---

## §4 Procedimento de build e publicação

**Atenção à linha atual:** este procedimento genérico contém comandos e bases
de rondas anteriores. Para a categoria atual, a entrada é R46 conforme
[`limites.md`](./limites.md); não use a imagem de restauração antiga abaixo
como base. O wrapper SYS_AI ainda fixa uiW, portanto não há autorização para
executá-lo sem atualizar sua referência e SHA-256 para R46.

```sh
# 1. Antes de compilar, verificar a referência e a SHA-256 de R46.
sha256sum _tools/downloads/girotron-15b-v13-sysai-window-smp4-avx-r46-final-test-order.img

# 2. Produzir um novo arquivo, sem sobrescrever R46, com BOOT.CFG preservado.
#    Só usar o wrapper depois de atualizá-lo para a referência R46 e validar o hash.

# 3. Registrar hash/tamanho e repetir testes QEMU; não alterar o menu da base.
```

O antigo wrapper uiT/uiU preservava `BOOT.CFG` byte a byte, mas não é o
procedimento vigente para R46. Não executar `Patch-Girotron-Menu.py` na linha
atual; alterações ao menu não fazem parte deste fluxo.

Checklist antes de publicar:

- [ ] `BUILD_*_EXIT=0` no log do build
- [ ] `Compressed root image:` presente (zlib) e imagem < 200 MB
- [ ] `# compile` de **cada** ficheiro alterado (um `# install` sozinho = não compilou)
- [ ] marcadores novos procurados no **destdir** (`/root/obj.i386/destdir.i386`), nunca na imagem comprimida
- [ ] imagem-base R46 e SHA-256 conferidos; imagem de saída nova, sem sobrescrever R46
- [ ] `BOOT.CFG` idêntico byte a byte à base R46
- [ ] log serial prova os marcadores da mudança e a captura mostra o desktop
- [ ] projeto e árvore de build sincronizados (`cmp` de `usbd.c`, `usbd_i386.c`, `usb_server.c`, `usb_hid.c`, `.cfg`, `girotron_desktop.c`)
- [ ] `tty00` = 0 ocorrências em código de driver/serviço (`R2`)

## §5 Procedimento de teste em hardware

1. Um arranque = **uma variável** (um controlador, um dispositivo novo, uma
   alteração). Se mudar duas coisas e falhar, não se sabe qual foi.
2. Recolher a `sonda.txt` **completa** (as duas amostras) e guardar com a versão
   da imagem no nome.
3. Ler por esta ordem: `boot.log` → `girotron-hdc.log` →
   `girotron-usb-hid.log` → estados `*.status` → nós de `/dev`.
4. Escrever a conclusão na §3 com a linha de log exata. Se não se conseguiu
   provar, fica em "Em aberto" — não em "deu certo".

## §6 Como acrescentar uma entrada

```
| `S8` | 2026-12-01 | <o que se fez, uma linha> | <linha de log exata + ficheiro> |
| `F8` | 2026-12-01 | <o que se tentou> | <como falhou> | <o que se fez em vez disso> |
```

Regras: uma linha por facto, evidência citável, nunca reescrever o passado. Se
uma entrada `S` for depois revertida, **não se apaga**: acrescenta-se `F` que a
referencia ("`F9` — reverteu `S6`, porque ...").

---

## §7 Documentos deste projeto e o seu papel

| Documento | Papel |
|---|---|
| `PROCEDIMENTO-GERAL.md` (este) | **regras + registo de evidências**; manda sobre os outros |
| `limites.md` | **estado atual, limites técnicos e linhagem da imagem R46** |
| `PRINCIPIO-DA-INTERFACE.md` | porquê a interface é como é (contrato visual e de entrada) |
| `CONTINUAR-PROJETO.md` | diário cronológico; entradas antigas são históricas |
| `marcos.md` | marcos com data e resultado (deu / não deu) |
| `MINIXAI.md` | subsistema MINIXAI/SYS_AI; evidência de imagem e limites são da R46 |
| `EOLITA-FAT-NTFS.md` / `AHCI-E-EOLITA.md` | histórico de Eolita/AHCI, não validação da R46 |
| `README.md` | ponto de entrada para quem chega |

Quando um destes documentos contradiz este, este ganha e o outro é corrigido na
mesma alteração.---

## AVISO CRÍTICO: `rc.local` das imagens (REGRA, 2026-12-14)

**O `rc.local` da RAM-root tem de ser, SEM EXCEPÇÃO, o da
`girotron-15b-eolita-noscan.img`** — `usr/etc/rc.local`, **109963 bytes**,
sha256 `10bf8f898e462fd3…` (verificado à parte com
`python3 _tools/tmp-dumpfile.py <root.mfs> usr/etc/rc.local /tmp/rc.local`).
É **este** o `rc` que monta as **partições reais do HD do HP EliteDesk 705 G1**.

**Qualquer alteração indevida que misture outro `rc` mais fraco quebra a montagem
das partições do HD real.** Já aconteceu: o agente substituiu o `rc.local` pelo
do projeto (`minix/releasetools/girotron_x86.rc`, **106106 bytes**, sha
`c92e5576…`) na montagem e **as unidades do HD desapareceram do Eolita**.

Regras obrigatórias:
- **NUNCA** substituir `usr/etc/rc.local` na camada llama2
  (`_tools/Make-Llama2Image.sh` não tem de o tocar).
- **NUNCA** acrescentar ao `rc` do arranque mounts novos (`procfs`, `devman`) nem
  subir `/service/devman` antes do `mount` — mexe no RS exactamente na fase em
  que o `at_wini`/`ahci` tomam o disco.
- **NUNCA** arrancar o `hdaudio` (ou outro serviço que morre) no arranque do
  desktop: coincide com a tomada do disco pelo `at_wini`/`ahci`.
- Antes de entregar: extrair o `rc.local` da imagem e confirmar **109963 bytes /
  sha `10bf8f898e462fd3…`**.---

## REGRA: som só DEPOIS de montar as partições (NUNCA no boot) — 2026-12-14

**O áudio só pode ser arrancado DEPOIS de as partições do HD estarem montadas.
NUNCA no arranque.** Arrancar o `hdaudio` (ou outro serviço de som) no arranque do
desktop coincide com a fase em que o `at_wini`/`ahci` tomam o disco e **parte as
unidades do HD real**.

Aplicação:
- `som_activate()`/o som é **a pedido** (clique/volume no desktop), depois do
  arranque e com as partições já montadas;
- **NUNCA** pôr som no `rc.local` nem no arranque do desktop;
- se o driver de som falhar, registar o estado em `/var/run/girotron-som.status`
  — não insistir nem reiniciar serviços de disco.---

## REGRA MASTER: LER o `.clinerules` ANTES de qualquer modificação no código — 2026-12-14

**LER o `.clinerules` INTEIRO antes de qualquer modificação no código.** Nenhuma
edição, build ou montagem de imagem começa sem rever o `.clinerules` e o
`INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md`. Em especial:
- `rc.local` = o da `girotron-15b-eolita-noscan.img` (109963 B, sha `10bf8f898e462fd3…`) — misturar outro `rc` parte as partições do HD real;
- USB/PS2: `girotron_usb_controller=ohci` **sem** `girotron_usb_legacy` em todas as opções (teclado/rato independentes da seleção);
- **som só depois de montar as partições** (nunca no boot);
- **rede a pedido** (`girotron-netinit` monta o procfs + refresca o `pci`, fora do arranque).