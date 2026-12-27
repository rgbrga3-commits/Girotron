INTERFACE e LENTIDÃO:
s causas reais da instabilidade do teclado/rato:
- LENTIDÃO ESFOMEANDO LOOPS E INSTABILIDADE : era o __filho da sonda de volumes do desktop__

- service refresh pci no netinit derrubava o USB/HID — o devmand perdia /sys/events (bailing out) e o cleanup parava usb_keyboard5/usb_mouse2.
O ciclo caía a 1 Hz enquanto o kbdmux/mousemux não abriam: desktop_tick_wait() era um pause() até ao alarm(1) (vigia: iteracoes/s=1 loop_lentas=4).
Cada frame custa ~28 ms (flush compara 3 MiB + repintura total) e o rato em movimento marca dirty em cada evento → 23 frames/s e cpu_self=68%.
/var/run/girotron-devmand.status "is a directory": o superviso escrevia o estado com > directo e o TERMINOU perdia-se (estado preso em EXECUTANDO pid=60).

SONDA:
sonda passou a ser SÓ LEITURA — static int sonda_write_probes (0 = omissão); a secção ESCRITA só corre com sonda + escrita na linha dos parâmetros (console_probe(window, slot, with_write)); sem o parâmetro diz nao executada….
SONDA_COUNT_LIMIT_CLUSTERS (1M clusters ≈ 4 GB) — acima disto a sonda não pede a contagem: a linha mostra livres=? / usados=? com o motivo ($Bitmap de N KB nao lido; em FAT só se usa o FSInfo, nunca a varredura do FAT).
SONDA_CHILD_MAX_SECONDS (80 s) — o filho arma alarm() (SIGALRM de volta a SIG_DFL, padrão de eolite_probe_device); ao prazo o pai publica o que já está escrito, acrescenta == sonda interrompida pelo prazo de 80 s (sinal N): relatorio PARCIAL == e o result fica Sonda PARCIAL (…). Nunca mais fica pendurada.
sonda_child_mode — o filho deixou de escrever no console_text (é a cópia do pai depois do fork(); era trabalho e páginas COW deitados fora).
Arquivo: minix/commands/girotron/girotron_desktop.c (linhas ~9437-9456)
Comando sonda agora faz fork() + execl("/usr/bin/sonda")
Não bloqueia a interface (non-blocking)
Removeu o console_probe embutido antigo
-----
### . Gerenciador de Status - Log Persistente

- __Arquivo__: `minix/commands/girotron/girotron_desktop.c`
- Nova constante `STATUS_LOG_PATH = "/var/run/girotron-status.log"`
- Função `status_log_write()` anexa linhas do painel ao log
- Chamada em `util_poll()` após leitura do Status (caminhos: `read_status_component`/`compact_service_status`/`UTIL_STATUS_PATH`)
- Incluído na `sonda_logs[]` para ser copiado no relatório


Boot:
Percebi a semântica: em modo **forçado** o `girotron_usb_legacy` é inerte (só conta no auto/companheiro), e a ordem de arranque é a da tabela (**EHCI antes do OHCI**). Para o AUTO(1) escolher o **OHCI**, a máscara tem de ser só `ohci` (o usbd cai no auto seguro se não houver OHCI). Vou:
- **entrada 1**: `girotron_usb_controller=ohci` (escolhe OHCI se existir; senão auto);
- **entrada 3 (OHCI)**: exatamente como a eolita-noscan (`controller=ohci`, **sem** o `legacy=1` que eu tinha acrescentado).
default=1
1. GiroTron (VBE; HDC USB auto 0xDA)       ... girotron_usb_controller=ohci
2. USB forcado UHCI                        ... girotron_usb_controller=uhci
3. USB forcado OHCI                        ... girotron_usb_controller=ohci   (sem legacy)
4. USB forcado EHCI                        ... girotron_usb_controller=ehci
5. USB forcado xHCI  
- coloque está regra no "rules" e nos arquivos de regras: se o boot detectar o emulador usb/ps2 usar em todas as opção a valvula (`controller=ohci`, **sem** o `legacy=1`)
- derruba o USB/mux: No `girotron-netinit` pus uma republicação do PCI com `service down pci` + `up` — reiniciar o PCI __derruba a enumeração HID__ (`usb_hid`/`devmand`) e mata a emulação PS/2 que alimenta `kbdmux`/`mousemux`.

RC:
Regras obrigatórias:

- __NUNCA__ substituir `usr/etc/rc.local` na camada llama2 (`_tools/Make-Llama2Image.sh` não tem de o tocar).
- __NUNCA__ acrescentar ao `rc` do arranque mounts novos (`procfs`, `devman`) nem subir `/service/devman` antes do `mount` — mexe no RS exactamente na fase em que o `at_wini`/`ahci` tomam o disco.
- __NUNCA__ arrancar o `hdaudio` (ou outro serviço que morre) no arranque do desktop: coincide com a tomada do disco pelo `at_wini`/`ahci`.

- O `PCI-INDISPONIVEL` acontece porque `/proc/pci` não existe. O nó é publicado pelo __serviço `pci`__ no procfs — e o procfs não estava montado. As tentativas anteriores montavam-no __no `rc.local` do arranque__, que é exactamente o que __partiu as unidades do HD__.
- Clue decisivo no comentário do build: **“O da base morria ao arrancar no HP (‘endpoint is not alive’)”** — ou seja, **qualquer** serviço arrancado a pedido morre no HP (não é o binário). Vou à fonte do MINIX ver quem devolve ESDEAD.
- (o RS recusa arrancar serviços cujo *label* não esteja lá — e o `mount` gerou um label sintético `fs_106_29f`)
- **A causa raiz!** O ramroot tem `/etc/system.conf` + `/etc/system.conf.d/` e lá dentro **só existem** `atl2, dec21140A, e1000, fxp, ipc, lance, rtl8139, rtl8169, usb_hub, usb_storage, virtio_net` — **não há `procfs`, `devman` nem `hdaudio`**. Em MINIX, 
o RS **recusa arrancar** qualquer serviço sem entrada em `system.conf` → é exactamente o `endpoint is not alive` (215). 

REDE:
 PCI-INDISPONIVEL resolvido por outra via:
- O problema era a rede depender do /proc/pci (que não existe). No girotron-netinit (só corre quando pede rede/inet) acrescentei uma deteção directa: se não houver /proc/pci, ele arranca os drivers ethernet por tentativa (e1000 → rtl8169 → rtl8139 → virtio_net), grava o escolhido em /var/run/girotron-net.driver e segue para inet+DHCP — sem depender do procfs.

Som:
## Driver HDA (Realtek) — __não havia no MINIX 3.3.0__
- Na árvore oficial __R3.3.0__: `minix/drivers/audio` tem __só__ `es1370`, `es1371`, `sb16`. Solução OpenBSD, o driver azalia.
- erros de permição: **Encontrei a causa raiz!** O `parse_config` consulta `/etc/system.conf.d/<nome-do-binário>` e **só depois** o `system.conf` global — como o meu binário de teste se chamava `/service/hello`, ele herdava as permissões do `service hello` (sem `UMAP`/`PRIVCTL`), e a minha entrada `service hdaudio` **nunca era lida**. O `-label` só muda o label, não o ficheiro consultado.
progresso: `sys_privquery_mem` mudou de `-210` para **`-1` (EPERM)** — o perfil de serviço está correto agora. Vou re-adicionar a auto-autorização do BAR (agora que o serviço tem `PRIVCTL` no seu próprio perfil):
- **CAUSA FINAL ENCONTRADA**: o `micro_delay()` do libsys usa `sys_getcpuinfo()` com um `struct cpu_info` cuja ABI não bate com a do kernel desta imagem → corrupção de stack → SIGSEGV em `0x178bfbfd`. **É o mesmo bug que o `ahci`/`at_wini` apanham.** Vou remover essa dependência do meu driver (espera própria, sem chamadas de sistema):
- descoberto: criar inodes novas na RAM-root não é visível ao MFS (a entrada aparece com 0 bytes) — a integração usa --rename de um slot existente (driver de uma placa DEC 21140A, hardware que não existe nestas máquinas → USB e NICs reais intocados).
- __A pedido — clique no ícone SOM__: no handler do ícone, antes de abrir a caixa, chama `som_activate()` (as partições já estão montadas) → o estado/volume passam a mostrar o resultado real e, se o HDA subir, o áudio fica disponível.


Dock - lançador de aplicativos:
- o **dock é gerado automaticamente a partir do `app_catalog[]`** (nome + **letra** + cor). :
o dock agrupa por letra num __submenu__, portanto o Player entra no submenu do 'P'.

Tela preta:
- Com `timeout=10` o monitor faz countdown com `awaitkey` — e no seu PC fica preso (teclado USB emulado pelo BIOS só responde a uma tecla). A correcção é pôr __`timeout=0`__: o ramo do código escolhe o `default` imediatamente, sem tocar no teclado. Isso é um patch de bytes na imagem (sem rebuild).
- logo o problema é a config (`i8042=on`), candidata. O que renderizou na linhagem v69/v86 foi __QEMU xhci + i8042=off__.
- Depois do VBE a tela fica preta porque __o KERNEL trava logo a seguir ao banner "MINIX 3.3.0", antes de arrancar o RS__. Não é o desktop, nem o `usbd`, nem o `/etc/rc` — é a __sequência de arranque do kernel__ (`prepare_boot`/`boot`, `smp_init`, `vm` init) imediatamente após `announce()`.
- __Causa raiz encontrada!__ `fpu_init()` → `enable_xsave_avx()` → executa a instrução __`xsetbv`__ (XCR0=AVX). Com `Opteron_G5` (AVX ligado) isso provoca o travamento. Vou confirmar testando com __AVX desligado__ (`-avx`).
- `XSTATE_AVX_MASK` está correto (x87|SSE|YMM=0x7); o `xsetbv` é que trava sob QEMU TCG. Vou fazer a **correção cirúrgica**: não executar OSXSAVE/xsetbv (mantém FXSR/SSE, que o desktop usa; AVX é dispensável para a interface).
- Correção aplicada: `if (c & (1u << 31)) return 0;` (hipervisor) antes do `xsetbv`; no ferro o AVX fica ativo. Vou reconstruir o doador.
-**Causa do ecrã preto identificada**: o desktop **não abre sem `/dev/kbdmux` e `/dev/mousemux`** (input server). Com QEMU ohci, o guest força OHCI, toma-o (mata a emulação PS/2) e, se o driver OHCI não enumerar os dispositivos, não há `mousemux` → ecrã preto. Vou inspecionar a enumeração/portas do OHCI.
- ## A causa raiz da tela preta (finalmente identificada)
O `/service/fb` __desta__ imagem só implementa `FBIOPUT_VSCREENINFO` (0x80605602) e `FBIOPAN_DISPLAY` (0x80605604) — __não tem os `FBIOGET_*`__ (confirmado por varrimento do próprio binário do `fb`). O desktop recompilado pedia os GET → `ENOTTY` (errno 25) → 300 tentativas → `goto fail` → tela preta. Varri também os 256 tamanhos possíveis do número do ioctl: nenhum aceite, o que provou que não era o tamanho.

REDE:
- O HDA não existe no MINIX 3.3 (só `es1370/es1371/sb16`) — limitação do SO. Vou investigar o `/proc/pci` (chave do "sem drive de rede"):
-**BUG DA REDE ENCONTRADO**: o `/proc/pci` imprime `10EC:8168` (maiúsculas) mas o netinit procura `10ec:8168` com `grep -q` *case-sensitive* → nunca casa → "SEM-DRIVER". Vou confirmar o resto e corrigir:
SOM:
Agora implemento o som: o MINIX 3.3 não tem HDA (confirmado no upstream), por isso faço o ícone de som real + arranque automático dos drivers que o MINIX suporta:

USB:
- documenta que msleep pode não acordar neste port e usa schedule()/yield justamente para evitar isso. 
- Os endpoints interrupt 1/1 e 2/1 falharam repetidamente. No OHCI encontrei a causa estrutural: essas transferências eram colocadas na lista bulk (BLE), enquanto a lista periódica (HCCA/PLE) nunca era ativada. 
-Os registros mostram que o OHCI recebe relatórios quando há atividade; no repouso, um TD interrupt sem conclusão após NAK é convertido em falha após 1 s e gera USB transfer failed. Vou corrigir a semântica: um ciclo periódico sem relatório vira conclusão vazia válida, erros reais do controlador continuam falhando, e o HCD conclui URBs interrupt após um único pacote em vez de exigir preencher todo o buffer.

-Os endereços confirmam que a pilha deveria ficar no intervalo 0xEFC00000–0xF0000000; vou capturar o erro e o mapa de regiões do VM no boot para separar falha de lookup de falha ao alocar as páginas.
- `start_pci_service` (686-749): o RC chega a arrancar o ACPI (linha 728), depois a **minha espera pelo marcador ACPI** (730-745), depois o PCI (749). Sob SDL o PCI nunca arranca. A minha espera é a única peça que acrescentei nesse troço — vou removê-la (o skip ACPI já está no C, com `derive_irq`).
- erros de inicialisação: o guest registra USBD: no forced host controller available, seguido de falha ao inicializar HCD; nenhum driver HID é lançado.

- __Causa encontrada!__ O log mostra que o OHCI __está visível__ (`class 0c0310 id 106b:003f`), mas __o meu guard__ o deixa ao BIOS mesmo forçado (`ohci kept by the BIOS…`) → não há transferência. Como o ecrã preto era afinal o AVX (já corrigido), o guard deixou de ser necessário. Vou removê-lo para o OHCI forçado transferir.
- O `hcd_os_regs_init` faz `sys_privctl` + `vm_map_phys`; a falha é no __mapeamento MMIO do BAR0 sob PAE__ (o mesmo bloqueio afeta o xHCI).
- O struct tem `phaddr` como `phys_bytes` (64 bits sob PAE). Se o **`usbd` foi compilado SEM PAE** (32 bits), há **desalinhamento do struct** cliente↔VM → o VM lê 8 bytes e daí o `0xffffffff...`. Vou ver a condição do `phys_bytes`.
- 15b - "no HP EliteDesk 705 G1 isso deixava o arranque com EHCI (pendrive high-speed) sem teclado nem rato, porque os dois são full/low-speed e o EHCI entrega-os ao companheiro OHCI"

PAE:
- Encontrei a causa provável do page fault: a primeira correção colocou também os segmentos ELF com conteúdo em demanda, antes de o loader copiá-los. 
- Os dados de memória agora mostram um erro concreto, não apenas travamento: o VM falha ao alocar páginas para o processo de boot (anon_pagefault: out of memory / prealloc failed).
- A pilha confirma que o kernel entrou em arch_shutdown e ficou aguardando teclado; o motivo fatal ainda não aparece no serial.
- Encontrei uma condição de corrida concreta no VFS: um worker podia receber uma requisição e perder o sinal antes de entrar em cond_wait, ficando com trabalho atribuído mas dormindo. Vou corrigir a espera para testar o estado sob o mutex e então reconstruir/testar a candidata PAE-only.
- Encontrei uma dependência diretamente ligada ao fallback: o serviço fb não tinha permissão IPC nem ACL PCI para consultar a BAR da placa. Como pci_init()/pci_first_dev() podem falhar fatalmente sem esse acesso.

- candidata concluiu a montagem inicial do imgrd/VFS e avançou até a IPC nº 48; depois, o marcador não mudou nas amostras seguintes. CPU0 continua em halt_cpu com interrupções habilitadas e os contadores IRQ avançam. Ainda não há marcador de handoff VBE. Vou mapear a sequência de IPC do init enquanto o limite de 360 s segue correndo.
- A depuração do v34 confirmou que os ramos de envio ao RS não são acionados. Como service usa _syscall síncrono, a falha pode ocorrer na espera da resposta: mini_receive também retorna EDEADSRCDST se o endpoint desaparecer após o envio. 
- Os dois testes do debugcon excluem os caminhos de endpoint inválido no envio e na recepção direta. No código do kernel, o ESRCH também pode surgir quando um processo bloqueado espera pelo RS e o RS termina: clear_ipc_refs() devolve EDEADSRCDST ao chamador. Vou rastrear a saída do RS e esse desbloqueio para identificar por que o servidor morre.
- Uma explicação mais provável: _syscall também converte uma resposta negativa enviada pelo próprio RS em errno; a ausência de eventos no debugcon é compatível com isso. Portanto, o ESRCH pode ser resposta do RS — não prova que o endpoint esteja morto. Vou localizar o ramo de RS_UP que retorna esse erro antes de alterar o boot.
- A v46 deixou claro que o serviço acpi não fica parado na inicialização: ele sofre SIGSEGV durante pci_scan_devices() (CR2 0xffffffff, erro de leitura de usuário). O trace ACPI pôde ser incluído porque o build anterior não recompilava esse driver; corrigi isso e agora vou mapear o EIP à linha/função exata para corrigir a falha, não contorná-la.
- O RC **espera** por `init_complete=0` do serviço PCI antes de pedir o `fb` — logo o bloqueio sugere que o init do PCI **não completou** (e a serial desligada esconde isso). O log `girotron-pci-init.log` está em RAM; vou capturá-lo via **QMP `pmemsave`** durante um arranque que encrava (`-avx`), sem reconstruir.
Duas coisas (importantes):
- **Fix 3 (echo) funciona** — a serial do v56 mostra o estado do RC (`terminal aceita escrita`, `iniciando ACPI`, etc.).
- **MAS** com o echo ligado o boot do v56 **parou após o ACPI** (debugcon sem `pci`/`fb`), porque o wrapper de arranque do ACPI devolve **127** (o mesmo bug do `run_with_timeout` para comandos rápidos). Ou seja, ligar o echo expõe esse bug e quebra o serviço. O **v55 (echo gated) PASSou**.

-(echo ligado) expõe o bug do run_with_timeout (127) e quebra o arranque — por isso o eco tem de ficar gated (off)

HD:
- o arranque do som via PCI conflita com HD.

- Encontrei pistas: em `eolite_open_source`, quando o FAT falha e se reabre em leitura, a flag de escrita pode ficar errada. ver flags.
- o ramroot **tem** nós de subpartição (`c0d0p1s0`, `c0d0p1s1`, `c0d0p1s2` — é onde assentam os volumes nos discos formatados por este projeto), mas o `eolite_scan_sources` só varria `p0..p3`. 
-## Outros pontos verificados — sem problema

- `eolite_open_source` começa por `eolite_close_volume(slot)`, que repõe `eolite_volume_open[slot] = 0`, desmonta FAT/NTFS e fecha o descritor → não há estado preso entre montagens.
- Quando o `gfat_mount` falha, o retry abre o dispositivo em `O_RDONLY` e passa `writable = 0` ao gfat; a flag `eolite_volume_writable_fd` fica a 1 mas já não é usada (as verificações de escrita usam `eolite_volumes[slot].writable`) → não há escrita em descritor só-leitura.
- O nó do disco inteiro só é tentado no USB (`/dev/usb_diskN`), por decisão correta e comentada (no LBA 0 de um disco com MBR não está um setor de arranque FAT).

-__CAUSA RAIZ DO HD CONFIRMADA__: o devman cria `/dev/c0d0p1` com `mknod`, mas o ramroot traz esses nomes __pré-criados como pastas vazias__ → `mknod` falha (EEXIST) e o serviço desiste
-**Confirmado**: o devmand só executa o upscript (o `mknod` é do script `block`) — logo as 429 pastas pré-criadas em `/dev` bloqueiam todos os discos.
-__faltava criar os nós de bloco__:

1. `/dev/MAKEDEV` existe no ramroot mas __nada o invocava__ — e nesta versão é a única via para os discos ATA/AHC
	
- erro revertido - Removida toda a maquinaria da descoberta por montagem (eolite_probe_*, eolite_drop_source, eolite_verify_after_probe) — era ela que deixava o Goto só com a RAM-disk.	
	
depois reverter o drive fat para 955446 b	
- Reverção: __`eolite_open_source()` também voltou à 1.ª implementação__ (a sua escolha): tirei o `eolite_device_probe()` do §33 — o `open` é direto (`O_RDWR` → `O_RDONLY` → `gfat` → `gntfs`). A consequência (um nó sem driver pode prender o `open`) está registada em §35.4 do log.
- um problema sério que eu próprio introduzi: o rescan em `/dev` no processo do desktop pode bloquear (é IPC para o devman) → ecrã congelado. Vou mover toda a enumeração para o **filho** (regra R3) e o pai só lê texto.	
-A causa está identificada: **a ACL `pci class` do `system.conf` não deixa o `ahci` ver o controlador SATA (classe 1/6)**. Vou ver o `system.conf` da imagem e a ferramenta de patch que já existe
- Causa-raiz (duas camadas, ambas só no ahci.c) - Erro ENXIO(6)
micro_delay(1000) no COMRESET prendia ahci_init com IRQ ainda desligada → substituída por um spin curto de leituras MMIO em port_hardreset.
ABI phys_bytes divergente: a árvore de construção (com patch PAE) compila o driver com phys_bytes = uint64_t em i386 → struct vumap_phys de 16 B; o kernel da imagem-base 15b não-PAE escreve 8 B ({u32 addr; u32 size}). Resultado: vp_size=0 sempre → EINVAL antes de qualquer issue CI na leitura do MBR → part[1..]=0 → EOF imediato em todas as partições. Correção mínima em setup_prdt: ler a saída do SYS_VUMAP no layout de 32 bits da imagem-base e copiar para o prdt local 




MFS:
__Descoberta importante__: o MFS da imagem usa blocos de __4096 bytes__ (`s_block_size = 0x1000`), não 1 KiB. Vou tornar o tamanho de bloco dinâmico.

- AO RETORNAR SUB PARTIÇÕES DO HD RETORNOU O ERRO DE PERMIÇÃO E NÃO MOSTRAVA NADA NAS UNIDADES DE HD MONTADOS NO EOLITA
- A causa restante de erro de sub partições: a sonda `/dev` do Eolita (`eolite_probe_child`) acrescenta **todos** os nós de bloco, incluindo subpartições. Vou filtrá-la também.
- O driver `ahci` morre com SIGSEGV dentro do `port_init()` e o log bufferizado esconde a linha. 
- A bisetcao por sonda deu resultado concreto — o port_init() não é o culpado, ao contrário do que parecia. A bisetcao mostrou que o crash é depois da inicialização (mapeamento, anúncio ou handler da IRQ).


###
Investigating stack corruption:
I think the pointer 0x48983000 could either be a physical address or a random pointer due to stack corruption. This might link back to the original stack issue. We previously addressed the syscall stack mismatch for k_percpu_stacks[0], so that gives me something to consider. I need to figure out if this pointer is causing new problems or if it’s just a result of ongoing issues.
Diagnosing kernel issues
It looks like the stack contents are invalid, which might explain the kernel failure. Perhaps I need to use the bt command in QEMU HMP, and while commands like info registers and x aren’t giving me a backtrace, I can still rely on things like info mem and dump-guest-memory for analysis. I might inspect the KERNEL MESSAGES section where QMP dumped addresses. There’s an issue with how the diagnostic code reads kernel messages, possibly causing critical bugs in instrumentation.
Analyzing AP startup issues
I'm considering if the original failure was due to AP startup timing and race conditions. I noticed that in the previous test's QMP at 65, only CPU3 was in the kernel while CPUs 1 and 2 reset. However, the recent instrumentation shows all APs completed their startup. The main change was splitting combined if (apic_send_init_ipi || apic_send_startup_ipi) into separate function calls. I wonder if that extra writing of memory between INIT and SIPI is fixing the timing issue, even if it seems negligible.

###
O dump recém-decodificado mostra duas falhas: o pckbd recebe SIGSEGV e o RS entra em panic ao configurar ACL PCI. Também há indício de que o MOD06 testado veio de uma compilação diferente do KERNEL preservado na imagem-base. Vou verificar a linhagem exata dos artefatos antes de alterar ou gerar outra imagem.

Encontrei a causa objetiva da falha: o aplicador exclui fb.c do patch VBE, e a build RAM-root não sincroniza depois o frontend já corrigido do projeto. Assim, tenta ligar chamadas antigas ausentes da biblioteca. 

A sincronização resolveu o link do framebuffer; a build avançou até outro bloqueio, agora um validador detecta que o ahci.c isolado não contém a chave sysenv exigida.

O bloqueio de USB vem do mesmo padrão: o builder 15b já mantém hcd.c, o agendador HCD e cabeçalhos sincronizados, mas a build RAM-root os deixa na cópia antiga. Vou reutilizar a lista de sincronização já estabelecida
A build agora chegou à etapa do boot monitor; o novo erro é um header de arquitetura (machine/fpu.h) ausente no objeto não-PAE, não uma falha de PAE/SMP. Vou verificar onde o header existe e como o wrapper de nbmake configura os includes
O header é um include padrão do contexto x86 já presente na árvore MINIX usada como seed, não faz parte do patch AVX; a cópia pristine simplesmente não o contém, embora o boot monitor o inclua.

- Encontrei por que a tentativa QMP não enviou eventos: em -display none, QEMU responde que usbkbd/usbmouse não estão ligados a um QemuConsole. Corrigi o runner para exigir SDL no modo QMP e estou trocando o teste para o caminho VNC/RFB, que valida os HIDs ativos e mantém cada tecla/clique pressionado tempo suficiente para o guest ler.

- Um ponto suspeito na v4 é que os testes AVX/SMP rodam em segundo plano assim que o desktop publica desktop.ready, 

- r11 isolou a falha: o od do MINIX imprime campos decimais zerados à esquerda (0000000000), e o script os comparava como texto com "0", rejeitando a entrada vazia válida depois da partição 0xDB. Vou corrigir para comparação numérica e então exigir evidência de marcador, escrita e read-back; os discos r11 ficaram intactos.

ultimas coreção j
usbd_i386.c — o auto nunca toma controladores do BIOS (EHCI/UHCI/OHCI): era isso que matava o teclado/rato. Só xHCI; os USB 2.0 passam a exigir pedido explícito.
usbd.c — o diagnóstico deixa de abrir o terminal a cada mensagem (pode bloquear/atrasar o USB); passa a canal aberto uma só vez e não bloqueante.
xhci.c — os erros de transferência (o bloqueio real da enumeração) passam a sair no terminal/painel, sem depender de sondas.

ERROS estrutural do minix
- A sonda mostrou uma hipótese de código concreta e diretamente ligada ao sintoma: read() de kbdmux/mousemux trata erros, mas ignora EOF; um descritor encerrado pode continuar pronto no select() sem produzir eventos nem redesenhos.

- A auditoria confirmou o ponto crítico: a transição precisa trocar tanto o bootstrap quanto as tabelas do kernel e do VM para entradas de 64 bits; só ampliar os endereços não ativa PAE. Estou mantendo a raiz do CR3 abaixo de 4 GiB e preparando alocação de dados até o limite físico de 36 bits.
- A evidência agora aponta para um panic real, não apenas para demora: o guest está dentro de arch_shutdown aguardando uma tecla, e o modo VBE deixa esse texto invisível
- A sonda confirmou que a pilha foi reparada (0x87d01 → 0xf0445ff8), eliminando o defeito original da entrada de syscall. 
- O panic ocorre em acl_init: o código percorre a tabela vmproc até além do fim do segmento gravável do executável VM. Os objetos VM no diretório de build têm datas misturadas (vários de 4/dez, outros de 5/dez), apesar do -B; isso indica módulos compilados com configurações incompatíveis.

- A sonda aponta que os APs chegam a ap_cpu_ready, mas o BSP trava depois na barreira wait_for_APs_to_finish_booting. Vou capturar os EIPs de todos os CPUs e o contador de conclusão para localizar onde cada AP para.
- O estado detalhado mostra que só o AP3 chegou ao kernel; ele aguarda boot_lock, enquanto AP1/AP2 permanecem em reset e ap_cpus_booted segue zero.

-BIOS/SMM podia reprogramar o vídeo e só tornar o framebuffer visível após uma tecla.
-erro 1: estruturado para 1 device usb(mais que isso ultraja o ddkit)
-O hunk #2 inclui `active_device`/`device_lock` (de outros patches) e falha por __CRLF/LF__ (`hcd_interface.h` tem CRLF; o `patch` remove CR do patch e não casa). Vou testar com `--binary`.

- A causa provável ficou concreta: ohci_run() entrava em ddekit_thread_msleep(1) após 32 polls, mas a própria implementação de timeout do DDEKit documenta que msleep pode não acordar neste port e usa schedule()/yield justamente para evitar isso. Vou trocar o sleep por yield cooperativo em cada iteração e validar a enumeração completa.

- __Encontrei o "logo"__: no driver de framebuffer `minix/drivers/video/fb/fb.c`, a função `fb_open()` chama `paint_bootlogo(minor)` / `paint_restartlogo(minor)` — pinta o logo do boot na tela quando o `/dev/fb0` é aberto. É esse o logo "injetado dentro do driver de vídeo".

- `ep0 ctx slot 1 speed 3 mps 64: 00000001 00400026 01297001 ...` → o meu fix do EP0 __pegou__ (dword0=1, DCS=1).
- `setup trb ctl 0x00030850 ... cycle 1` → mas __0x850 & 1 = 0__, ou seja o TRB vai no ring com __Cycle Bit = 0__ enquanto o EP0 tem DCS=1. Daí o silêncio total.

Confirmado nos dois sítios: `input_endpoint[0] = interval << ...` também deixa **EP State = 0**. Ambos têm de ser **1 (Running)**.
Num dispositivo __SuperSpeed__ o driver:

1. faz `PR` (Port Reset) — mas uma porta USB3 exige __WPR (Warm Port Reset)__; um `PR` num link SS pode deixá-la em Polling/Compliance;
2. continua a ver `speed ID 4` e desiste — __sem nunca repor a porta nem devolver o dispositivo ao BIOS__;
3. e como o pendrive era também o __disco de arranque__, o reset atinge o próprio dispositivo de onde o sistema arrancou.

correção geral usb-urbs em uma linha
Correção: `ddekit_thread_schedule()` dentro do laço

__Encontrei o bug que explica o teu PC__: o `xhci_find_pci_device()` repõe os filtros `ANY_ID` __depois__ da chamada, em vez de antes — por isso a procura do __2.o xHCI__ falha sempre (`candidate 1: no further ... found`), apesar de o teu HP ter `USB[1] 0.16.1 xHCI 1022:7814`. Vou corrigir.

o risco real: o meu `xhci_wait_transfer()` faz *busy-poll* __sem ceder o processador__, e como corre a prioridade 2 (acima da dispatcher, prio 0), pode impedir a receção de mensagens — exatamente o que trava a entrega de URBs.

falta: o ddekit_thread_msleep/acordar de threads (é o que trava o worker do rc, o do xHCI e — muito provavelmente — a entrega de URBs ao usbd).

`ddekit_dispatcher_stats()`. __Sem I/O dentro da dispatcher__ (foi o I/O dela que travava o arranque

à raiz do bloqueio do `dd` — e ela é a __mesma família__ do problema do `msleep`. 
Aqui está, com o caminho exato e o teste que falta.
## Caminho do `blocking_urb_submit` (o que prende o `dd`)
`usb_storage` → `blocking_urb_submit(urb, mass_storage_sem, ...)`:


Encontrei a regressão: o patch usbd-root-ports torna port_device[] um array e põe um USB_ASSERT que faz exit() se uma porta reportar CONNECTED duas vezes. Se o xhci_scan_port não guardar o estado da porta, o scan seguinte (10 ms depois) mata o usbd a meio da enumeração. Confirmo no código.
O `ddekit_sem_down` cede via `_ddekit_thread_schedule()` (cooperativo). O worker só não acorda se o temporizador que chama `_ddekit_thread_wakeup_sleeping()` deixar de disparar. Vou ver quem chama isso.
O worker acorda __uma vez__ e fica preso no `ddekit_thread_msleep(5)` da 2.ª iteração, exactamente quando a `hcd_device_thread` (prioridade 2) começa a enumerar.
__Causa raiz:__ no libddekit, `ddekit_thread_msleep()` depende de `_ddekit_thread_wakeup_sleeping()`, que só a `dispatcher_thread` (prioridade 0, *"runs only when no other ddekit thread is ready"*) chama ao receber uma mensagem/CLOCK. Quando a enumeração entra, o worker deixa de ser acordado → ninguém lê o anel de eventos → nem o evento de conclusão nem o *timeout* (contado pelo próprio worker) acontecem. __Não é o xHCI nem o `usbd.c`__ — é o mecanismo de acordar threads do DDEKit/MINIX.
__Segunda causa encontrada:__ `ddekit_sem_down_timed()` __não está implementado__ (chama `ddekit_panic`), e o `hcd_urb_scheduler_task` usa-o depois de entregar cada URB. Isso mata o scheduler no primeiro URB (GET_DESCRIPTOR), e o `SET_ADDRESS` nunca é entregue. Vou ver o ciclo completo e quem usa `down_timed`.
__Segunda correção confirmada!__ O `SET_ADDRESS` agora é entregue: `SET_ADDRESS URB event received` → `address-device command completed` → `SET_ADDRESS URB handled`. A enumeração continua. Vou seguir.
Depois de provar que o worker de eventos nao acorda (1.3), a enumeracao passou
__Bulk: os URBs não chegam ao `xhci_submit_bulk`__ — o serial do ensaio com pendrive só tem `driver usb_storage matched`, __zero `submit bulk IN`__. Logo o bloqueio está a montante (cliente DDEKit/URB scheduler), igual em classe ao HID. Vou comparar o `usb_storage` e, sobretudo, ver se o __cliente DDEKit USB__ espera por completions com `msleep`/`sem_down` (o mecanismo partido).
__Achado maior:__ no ensaio com pendrive __não há `submit bulk IN` *nem* `control submit` após a enumeração__ — ou seja, __nenhum URB de cliente__ (do `usb_storage`/`usb_hid`) chega ao HCD. O `usb_client.c` não bloqueia (modelo assíncrono), logo o bloqueio está no __servidor de URBs do `usbd`__ (`usb_server.c`).
O `submit_urb` __rejeita__ URBs se `_devices[drv->dev].dev == NULL` (linhas 400-406) e traça `urb rejected`. Se o registo do driver não ficou ligado ao dispositivo, todos os URBs caem


+a processar o anel na propria thread que espera (`xhci_wait_transfer()` em
+`xhci.c`, chamado por `xhci_submit_control()` e `xhci_submit_bulk()`). Com isso
+o `GET_DESCRIPTOR` completou, mas o `SET_ADDRESS` ficou preso:
* `hcd_urb_scheduler_task()` (`hcd_schedule.c`) usava
\+ `ddekit_sem_down_timed()`, que **nao esta implementado** no libddekit deste
\+ port (`semaphore.c`: `ddekit_panic("not implemented!")`). O scheduler
\+ entregava o primeiro URB e morria; o seguinte nunca era entregue. Passou a
\+ usar `ddekit_sem_down()`.


erro do IMGRD
A pista agora está bem mais específica: o bloqueio ocorre na validação do vetor de I/O antes de o callback do imgrd executar. Isso confirma um erro de tamanho vindo do solicitante; não confirma que VBE o cause.

coreção do ERRNO 2
Corrigi a causa do ERRNO 6 no teste: o QEMU anterior estava sem o disco IDE que fornece /dev/c0d0. Repeti o boot com o disco HDC conectado em snapshot. O serviço registrou RAW_OPEN_OK, e a tela mostrou “REGIÃO PRONTA — REGISTROS: 2”.

solução da tela preta
hook prendente loop dentro do VBE(awaitkey)
1- apertar espaço ate o beep ao carregr os modulos
2- Encontrei e corrigi um erro no runner: o bootloader do MINIX escolhe a opção padrão ao receber Return, então enviar só 1/3 não iniciava a opção pretendida; alguns pilotos anteriores não contam como células válidas. 

correção do erro HDC 2
 PCI terminou com retorno -19 (ENODEV, exit 237), seguir esse retorno até a chamada de sys_getmachine() no PCI e buscar uma correção verificável, 
sem tratar o log verbose como solução.
Search for sys_getmachine|pci_init|EN
mas a chamada do HDC ao RS falha com EDEADSRCDST (“endpoint especificado não está vivo”, erro 215); por isso o HDC retorna IPC 2.
A imagem foi reconstruída diretamente da 15b. A nova tabela agora contém a região HDC 0xDA de 64 MiB separada da partição de log 0xDB; as oito verificações automatizadas passaram e a referência continua com o mesmo hash. Vou testar agora a imagem sozinha como único USB no QEMU, em snapshot, para confirmar que o próprio pendrive virtual é detectado pelo HDC sem tocar na referência nem nos registros anteriores.

O "mouse unavailable -5 /
AUX 0xf4 returned 0xfe" do console aparece em outro boot: init do mouse
intermitente.

##########################################################################################
prompt do CLAUDE para investigar no agente copiloto
O app DISK falhou: "erro 2x, servidor HDC indisponivel". Diagnostique antes de
alterar código. Nenhuma escrita no disco de dados até o serviço responder.

1. Confira no Iniciar-GiroTron-HDC-QEMU.cmd como a imagem de boot e o disco
   IDE são anexados. Se o disco de dados for o primeiro IDE do guest, ele será
   /dev/c0d0 e não /dev/c0d1; ajuste backend e documentação conforme o fato.
2. Boot pela entrada "diagnóstico VGA", login root, comandos só de leitura:
   ls -l /dev/c0d*; ls -l /service/girotron_hdc; grep girotron /etc/system.conf;
   ls -l /var/run. Depois inicie o serviço manualmente (sintaxe de service(8))
   e registre o erro exato na tela. Informe o errno NUMÉRICO que a UI exibe.
3. Confirme se o binário e a entrada system.conf estão na imagem (como ocorreu
   com mod08_mfs, verifique módulo de boot vs destdir).
4. Corrija a causa confirmada. Em paralelo: rc.local deixa de descartar stderr
   (log em /var/run/girotron-hdc.log); o serviço publica o endpoint antes de
   abrir a região crua e reporta "raw indisponível (errno N)" em vez de sair;
   a UI diferencia endpoint ausente, falha de IPC e erro do dispositivo.
5. Antes de qualquer formatação: rode Test-GiroTron-HDC-Disk-Integrity.py verify
   contra o baseline e peça nova confirmação explícita ao usuário.
6. Não declare pronto sem: learn, reinício da VM com o mesmo disco, recall,
   e verify do baseline (MBR e áreas fora dos LBAs 2048-133119 intactos).
   
##########################################################################################

Terminei as alterações e a validação. Resumo do que fiz e do que ficou verificado.

## Diagnóstico: porque só o primeiro dispositivo HID funciona

Segui a cadeia completa no código real (árvore `/root/minix-src` no WSL + cópia do projeto) e confirmei que um dispositivo HID só recebe entrada se percorrer **toda** esta cadeia:

1. `usbd` enumera → `device_connect_callback` (`minix/lib/libddekit/src/usb_server.c`) publica dispositivo+interface no **devman**;
2. `devmand` faz match por `bInterfaceClass/SubClass/Protocol` (`match_usb_driver`) e inicia **um processo por dispositivo**: `service up /service/usb_hid -major M -devid D -label <devprefix><dev_id>`;
3. o **RS** só envia `DEVMAN_BIND` se `rpub->devman_id != 0` (`minix/servers/rs/manager.c:684`);
4. o **devman** reencaminha o bind a `usbd` → `add_acl(dev_id, interface, ep)`;
5. o driver chama `usb_init()` (`minix/lib/libusb/usb.c`) → `USB_RQ_INIT` → `register_driver` → só então recebe o dispositivo.

O `usb_hid` é **passivo** (ignora o `-devid`): se os passos 2→4 não acontecerem, o segundo dispositivo **não tem driver nenhum** — exatamente o sintoma.

**Evidência de logs de 20261122** (não é hipótese):
- `sequential-hotplug.results.txt`: `register_count_after_keyboard=1`, `register_count_after_mouse=1`, `register_endpoints=['65565']`;
- no serial, o dispositivo 2 **enumera** (slot 2, porta 2, endereço 2, `device configured`) e existe **um único** `USB_REGISTER_DRIVER` → nenhum segundo endpoint registado;
- `devmand-debug` tem **2** registos (65565 e 65567) → o número de instâncias é **não determinístico** entre boots;
- `pci-class-fix` tem `USB_DEVICE_CONNECT` com id repetido (`0, 1, 1`);
- portas trocadas trocam qual dispositivo funciona → o critério é “primeiro ligado”;
- as mensagens `USB_HID:` do processo cliente **não** chegam ao serial (só o `usbd` escreve em `/dev/tty00`) — era o teu ponto cego.

## Validação executada

- `usb_hid.c` **compila e liga** com o cross-toolchain (`-Werror`) — binário `usb_hid` regenerado;
- `usb_server.c` **compila** com `-Wall -Werror`; a `libddekit_usb_server.a` regenerada contém as novas mensagens (`strings` confirma `USBD-DISPATCH:`, `bind ok dev_id=%d ep=%d`, `urb rejected: driver ep=%d dev_id=%d`, …);
- o patch **aplica-se** a um ficheiro pristino e **reproduz exatamente** a árvore; o `-R --dry-run` no estado atual também passa (sem alterações de fim de linha espúrias: 91+/4−);
- `sh -n` do aplicador OK e as 4 entradas verificadas.


Árvore de decisão: sem `USB_HID-TRACE: service label=…` → o `devmand` não iniciou a 2ª instância; `bind requested` sem `bind ok` → o bind falhou e a mensagem diz porquê; `bind ok` sem `register` → o RS matou o serviço; `register` + `endpoint ready` sem eventos → o problema é URB/xHCI.

- Os traces são de diagnóstico; devem ser removidos/limitados antes de uma imagem de produção.


####################################################################################################











































































































































---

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