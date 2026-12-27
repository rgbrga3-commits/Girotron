# Caminho das pedras: GiroTron como sistema de pendrive baseado no MINIX 3

> Estado da imagem atual: R46 inicia a interface e passou os testes SYS_AI,
> SMP e AVX no QEMU, mas nao foi validada em hardware fisico. Este roteiro e
> suas evidencias anteriores nao sao prova de FAT/NTFS, AHCI, USB/input ou
> compatibilidade fisica na R46. Use [limites.md](./limites.md) como fonte
> atual e nao misture modulos de imagens antigas.

## Objetivo e escopo

Este documento organiza o trabalho para transformar o protótipo GiroTron em
uma distribuição inicializável e utilizável a partir de um pendrive. A
prioridade é o boot em hardware real; shell, ambiente de desenvolvimento,
Python, persistência e suporte a periféricos vêm em etapas testáveis.

“Sistema próprio” ou “distribuição GiroTron” descreve a identidade, seleção de
software, configuração e experiência do produto. Não significa que o kernel e
todos os componentes passem a ser código original ou proprietário. O projeto
parte do MINIX 3.3 e inclui componentes de terceiros: antes de distribuir,
identifique as licenças de cada componente, preserve avisos e cumpra as
condições aplicáveis. Não remova atribuições ou avisos exigidos. Branding
próprio na interface não substitui essa revisão.

## Estado confirmado

| Área | Estado atual | O que isso não comprova |
|---|---|---|
| Boot por USB | QEMU inicia a imagem BIOS, carrega kernel e módulos e chega ao desktop GiroTron. O usuário também confirmou o boot da candidata e a chegada ao desktop em computador físico. | Compatibilidade geral com todos os firmwares/controladores; uma única confirmação física não é uma matriz de suporte. |
| Tela durante a carga | O menu e a leitura de `/mod06_memory` aparecem em VGA; VBE é ativado depois que os módulos BIOS terminam de carregar. | Que VBE seja suportado em todos os adaptadores/monitores. |
| Raiz do sistema | O MFS completo é incorporado ao módulo `memory` como `imgrd` e montado como raiz RAM. O boot não depende de `cdprobe` nem de um HCD MINIX para montar essa raiz. | Persistência de arquivos do sistema ou de `/home`; a partição HDC guarda o journal GiroTron, não um sistema de arquivos geral. |
| Desktop | `rc.local` inicia entrada, framebuffer e `girotron --desktop`. A candidata recente abriu o desktop em 1024×768 no QEMU e, conforme o usuário, no computador físico. | Operação completa após abrir todas as aplicações; abrir o console trava o sistema. |
| Console no dock | O usuário relatou travamento ao abrir. O código fecha os dispositivos de entrada do desktop, cria um processo com `fork`/`execlp("girotron")` e espera o fim dele. | Ainda não há causa raiz isolada nem uma aplicação terminal embutida funcionando. |
| Shell, Python e compiladores | Há um console de linha de comando separado, cliente/serviço HDC/SDM e suporte opcional ao TinyPy documentado no README. | Um shell gráfico com compatibilidade BSD completa, CPython integrado, compilador nativo ou autodesenvolvimento. |
| USB após o boot | O xHCI usa polling de eventos a cada 10 ms, sem depender de IRQ legado/MSI. QEMU enumerou `/dev/usb_disk2`; HDC obteve `RAW_OPEN_OK`; o log foi escrito e relido na partição separada 0xDB antes da formatação. | A região HDC crua 0xDA permaneceu byte a byte inalterada no ensaio. A correção ainda não foi comprovada no computador físico nem em todos os controladores. |
| UEFI | O caminho implementado é BIOS/Legacy BIOS. | Boot UEFI nativo ou Secure Boot. |

O log serial da candidata contém `GiroTron: rc.local started`,
`GiroTron: framebuffer service active` e `GiroTron: launching desktop`. Como
`console=console` direciona mensagens do kernel para VGA, o log serial não é
um registro completo dos erros do kernel. As capturas e o desktop ativo
confirmam o progresso observado; não se deve inferir mais do que isso.

## Arquitetura USB: duas coisas diferentes

É importante não confundir:

1. **Inicializar a partir do pendrive:** firmware BIOS lê o carregador, o
   kernel e os módulos da imagem. O MINIX inicia com uma raiz completa em RAM.
   Esse é o caminho atual. Não é necessário implementar xHCI só para que o
   firmware leia o boot.
2. **Usar o USB depois que o kernel inicia:** teclado, mouse, armazenamento,
   rede e outros dispositivos precisam de drivers do sistema iniciado. A
   imagem atual inclui o caminho xHCI de armazenamento e testa sua enumeração
   em QEMU; hardware mais antigo pode exigir EHCI/OHCI/UHCI.

Na imagem final, o mesmo pendrive contém o boot BIOS, uma partição HDC crua 0xDA
e uma partição de log 0xDB. A raiz `imgrd` continua em RAM e alterações comuns
de arquivos desaparecem ao reiniciar; o HDC persiste o journal GiroTron, mas
não monta `/home` nem oferece um sistema de arquivos geral. Após enumerar o
USB, o sistema valida o marcador da partição 0xDB e grava nela sem formatar
nem escrever na área HDC 0xDA. Esse caminho foi comprovado em QEMU, ainda não
em um novo boot físico.

## Fase 0 — preservar e tornar a build reproduzível

1. Mantenha a imagem original e cada candidata separadas. Não grave imagens de
   teste sobre a única cópia funcional.
2. Registre para cada build: commit/estado da árvore MINIX, patches aplicados,
   toolchain, tamanho, SHA-256, parâmetros QEMU, log e captura de tela.
3. Use a árvore já preparada no WSL `GiroTronUbuntu2204`, em
   `/root/minix-src`. O projeto Windows está disponível no WSL em
   `/mnt/c/Users/Windows/Downloads/projetos/girotron-minix`.
4. Antes de recompilar, verifique a árvore e o destino de saída. O gerador
   recusa sobrescrever um arquivo de saída existente; escolha sempre um nome
   novo para a candidata.
5. Preserve todas as alterações locais no MINIX. O aplicador de patches
   interrompe em conflitos não reconhecidos; não resolva conflitos com reset,
   checkout destrutivo ou cópia indiscriminada.

O aplicador do projeto é
[`minix/patches/apply-girotron-minix-patches.sh`](./minix/patches/apply-girotron-minix-patches.sh).
Ele verifica/aplica patches à árvore MINIX e copia componentes GiroTron
ausentes. O instalador de configuração `girotron_x86.rc` é incorporado pelo
gerador da imagem.

## Fase 1 — congelar e validar o caminho BIOS→RAM-root→desktop

### Fluxo atual

1. O firmware BIOS carrega a imagem USB e inicia o bootstrap MINIX.
2. O carregador mostra o menu e lê o kernel e os módulos ainda em modo texto
   VGA. Patches de leitura BIOS e read-ahead existem porque o módulo grande
   da raiz é lento para ler.
3. `module_init()` termina de carregar os módulos; então o bootloader ativa
   VBE e transfere o controle ao kernel.
4. O módulo `mod06_memory` contém a raiz MFS de 320 MiB, comprimida em zlib.
   O serviço de memória expõe a imagem como `imgrd`; `rootdevname=imgrd` faz
   dela a raiz do VFS.
5. O `rc.local` cria os nós de dispositivo necessários, inicia `input`,
   `pckbd`, o serviço de framebuffer e o desktop GiroTron.

O gerador principal é
[`Build-GiroTron-RAMRoot-Image.sh`](./Build-GiroTron-RAMRoot-Image.sh); a
configuração de inicialização fica em
[`minix/releasetools/girotron_x86.rc`](./minix/releasetools/girotron_x86.rc).
O tamanho de RAM de 1 GiB foi usado no teste QEMU; a raiz de 320 MiB não é a
memória total necessária para o sistema.

### Reproduzir no QEMU

No Windows, o comando abaixo usa a imagem de teste e o mesmo caminho USB/BIOS
validado. Ajuste somente o caminho do arquivo se estiver em outro local:

```powershell
& 'C:\Program Files\qemu\qemu-system-i386.exe' `
  -name GiroTronUSB `
  -machine pc `
  -m 1024 `
  -drive 'if=none,id=u,format=raw,file=C:\Users\Windows\Downloads\projetos\girotron-minix\_tools\test-results\girotron-15b-restauracao-base-20261118.img,snapshot=on' `
  -device piix3-usb-uhci `
  -device usb-storage,drive=u,bootindex=0 `
  -display sdl `
  -serial stdio `
  -snapshot
```

O identificador do drive deve ser `u`, como em `drive=u`. Uma tentativa com
outro identificador parou no bootstrap com `Can't read CD`; a execução com a
configuração acima chegou ao desktop.

### Gerar uma candidata nova

No WSL, construa com um nome ainda não existente:

```sh
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
sh ./Build-GiroTron-RAMRoot-Image.sh \
  /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/girotron-15b-restauracao-base-20261118.img
```

O gerador depende da árvore `/root/minix-src`, do `destdir.girotron` e do
`nbmake-i386` já preparado. Não escolha o caminho da imagem original nem um
arquivo de saída existente. Após a build, salve o hash com:

```sh
sha256sum /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/test-results/girotron-15b-restauracao-base-20261118.img
```

### Critérios para aceitar esta fase

- Captura do menu e dos módulos em VGA durante o carregamento.
- A raiz passa a iniciar os serviços sem buscar CD (`cdprobe` não deve ser
  caminho necessário).
- O serial ou a tela confirma os marcos de `rc.local`, framebuffer e desktop.
- Desktop permanece funcional por pelo menos 10 minutos, sem congelamento,
  reinício ou page fault observável.
- Teclado, mouse, abrir/fechar janelas e retorno ao desktop são testados.
- QEMU passa antes de qualquer gravação física; registrar versão, comando,
  hash, log e capturas.

## Fase 2 — corrigir o console que trava

O dock atual não desenha um terminal dentro da janela. A função
`launch_console()` em `minix/commands/girotron/girotron_desktop.c` fecha
`/dev/kbdmux` e `/dev/mousemux`, faz `fork()`, executa `girotron` e espera
`waitpid()`. Isso inicia a interface de linha de comando normal do processo
filho; não há, nesse caminho, emulador de terminal, PTY ou troca validada
entre a tela VBE e um console textual. O travamento observado deve ser
reproduzido com logs antes de atribuir uma causa. O simples fato de o filho
ser iniciado não prova que entrada/saída e tela estejam disponíveis.

Plano de diagnóstico e correção:

1. Reproduzir em QEMU e registrar a última tela, serial, estado do processo
   desktop/filho e se o teclado ainda é consumido por `pckbd`.
2. Separar os casos: falha ao iniciar o filho, bloqueio esperando entrada,
   teclado sem eventos, saída direcionada à tela errada e framebuffer sem
   redesenho. Adicionar mensagens de erro explícitas e retorno garantido à
   interface; não deixar o desktop suspenso sem estado visível.
3. Escolher uma implementação suportável:
   - **Terminal dentro da GUI:** usar uma PTY disponível no MINIX, desenhar
     saída e cursor no framebuffer, encaminhar teclado e cuidar de resize,
     sinais, saída do processo e restauração do foco; ou
   - **Console em terminal real:** iniciar um shell num TTY/serial escolhido,
     documentar o dispositivo e implementar uma troca de modo/tela que possa
     ser revertida. Isso não é o mesmo que a janela do desktop.
4. Primeiro validar um shell MINIX simples, sem alterar shell nem compilador.
   Em seguida acrescentar comandos GiroTron e IPC HDC/SDM como ferramentas
   usuárias do shell.
5. Testar repetidamente abrir, digitar, executar comando conhecido, `exit`,
   voltar à GUI, reabrir e fechar a janela. Testar também EOF, erro de `fork`,
   filho encerrado por sinal e falha da PTY/TTY.

Não é necessário escrever um kernel novo para ter um produto GiroTron. A
prioridade é integrar um shell de usuário funcional ao desktop, mantendo a
separação de processos e os mecanismos de proteção do MINIX.

## Fase 3 — comportamento USB em hardware físico

Faça este teste apenas depois que a fase QEMU estiver reproduzível. Use um
pendrive de teste cujo conteúdo possa ser apagado e confira duas vezes o
dispositivo selecionado pela ferramenta de gravação. Nenhum passo deste guia
grava o pendrive automaticamente.

1. Grave a imagem `.img` como imagem raw/DD; não a trate como instalador ISO
   híbrido sem confirmação do formato da candidata. Faça backup do dispositivo
   de teste antes da gravação.
2. No BIOS/UEFI, selecione USB Legacy/CSM ou o modo de boot BIOS equivalente.
   A imagem atual não oferece boot UEFI nativo. Secure Boot não faz parte do
   caminho implementado.
3. Comece com periféricos simples e registre modelo do computador, firmware,
   porta usada, modo de boot, sinal de vídeo e tempo por etapa.
4. Confirme se o firmware emula teclado PS/2. O desktop testado inicia
   `pckbd`/`input`; isso não equivale a um driver de teclado USB do MINIX.
   Num computador sem emulação legada, teclado e mouse podem deixar de
   funcionar depois que o kernel assume o controle.
5. Repita em pelo menos dois computadores diferentes antes de declarar
   suporte físico geral. Se falhar, capture a tela e identifique o último
   estágio; “tela preta” sozinho não distingue leitura lenta, perda de sinal,
   VBE incompatível ou kernel parado.

O usuário já confirmou um boot físico da candidata até o desktop. Para fechar
o aceite físico inicial, falta registrar o modelo/configuração desse teste,
entender o travamento do console, verificar teclado e mouse após o boot e
repetir em mais de um computador. Aceite físico: boot BIOS pela USB, módulos
lidos, raiz montada, desktop visível e utilizável, entrada operável, sem
intervenção em disco interno. Registre separadamente qualquer computador não
suportado. Não prometa boot em todo PC baseado apenas em QEMU.

## Fase 4 — compatibilidade e identidade de distribuição

1. Manter a ABI e as interfaces MINIX enquanto forem úteis; não chamar isso
   de compatibilidade BSD total. “Compatibilidade BSD” precisa ser definida
   por APIs, chamadas de sistema, bibliotecas e aplicações-alvo, e medida com
   testes.
2. Consolidar patches de diagnóstico temporários e separar os que são
   necessários ao produto. Manter patch de branding na build; a imagem precisa
   ser regenerada depois de recompilar o executável instalado na raiz.
3. Definir lista de pacotes, configuração de serviços, boot menu, mensagens de
   erro, documentação, versões e política de atualização. Remover nomes
   visíveis desnecessários na interface não significa remover avisos de
   licença.
4. Criar uma lista de materiais de software (SBOM): componente, versão,
   origem, licença, alterações locais e forma de redistribuição permitida.
   Revisar especialmente MINIX, toolchain, TinyPy, fontes e utilitários
   importados antes de distribuir ou fechar componentes.
5. Separar saída de produção de builds de diagnóstico, que podem expor logs ou
   parâmetros temporários.

## Fase 5 — persistência e uso do pendrive como disco

Escolha deliberadamente um dos modelos:

### Modelo A: Live RAM, sem persistência

A imagem atual segue sendo a raiz após o boot; mudanças desaparecem ao
reiniciar. É a rota mais curta para demonstração e recuperação. Para os dados
do usuário, será preciso exportar por rede ou dispositivo externo suportado.

### Modelo B: Live RAM com partição de dados persistente

O sistema operacional continua em RAM; uma partição gravável guarda
`/home`, documentos e journal HDC. Para MINIX acessar essa partição após o
boot, é necessário suporte funcional ao controlador host e armazenamento USB,
ou uma estratégia alternativa explicitamente implementada. Também são
necessários montagem/desmontagem segura, sincronização, tratamento de remoção,
espaço insuficiente e recuperação após perda de energia.

**Estado nesta revisão:** o journal HDC cru persistente está implementado na
partição 0xDA de 64 MiB. Em QEMU com uma única unidade USB, a formatação gravou
o superbloco com CRC válido; após reiniciar, o HDC reconheceu o formato e o
log 0xDB foi gravado e lido de volta. O log USB não faz probe nem escrita antes
de 0xDA estar formatada. Isso não implementa montagem de `/home`, FAT32 ou
persistência geral de arquivos. A validação física deste build ainda está
pendente; usar somente uma mídia de teste ou backup integral ao testar em
hardware real.

### Modelo C: sistema raiz instalado no próprio USB

O VFS usa uma raiz em dispositivo USB depois do boot. Esse modelo exige que o
driver USB e o armazenamento estejam disponíveis antes da montagem da raiz,
além de lidar com identificação do dispositivo, atrasos, erros de I/O,
reinicialização e escrita consistente. É consideravelmente mais complexo que
embutir a raiz no módulo `memory`.

**Recomendação:** primeiro estabilizar A; depois implementar e testar B. Só
seguir para C se existir requisito concreto para uma raiz gravável no USB.
Uma falha de xHCI não deve bloquear o boot A enquanto o BIOS consegue ler os
módulos.

## Fase 6 — USB host e periféricos pós-boot

Se B ou entrada USB nativa for necessária, tratar o controlador host como um
projeto independente:

1. Auditar o que já existe no checkout: além de `usbd`, MUSB para ARM e
   alterações DDEKit/PCI, esta árvore empacota uma base xHCI i386 e a
   integração de build/configuração. O fluxo foi exercitado em QEMU com uma
   unidade USB: PCI, `at_wini`, enumeração de armazenamento, HDC cru e escrita
   de log 0xDB após formatação foram confirmados. Isso não comprova
   compatibilidade xHCI em hardware físico nem USB HID.
2. Priorizar xHCI para PCs modernos e definir também se EHCI/UHCI/OHCI são
   metas de compatibilidade. Usar código BSD como referência respeitando sua
   licença e a especificação USB.
3. Construir em incrementos: detecção PCI/BAR/IRQ/bus mastering; reset e
   rings DMA; porta e eventos; enumeração; transferências de controle; bulk;
   driver USB Mass Storage (BOT/UAS conforme escopo); integração com block
   device e mount. USB HID é outro driver/caminho e precisa de validação
   própria.
4. Testar cada etapa em QEMU com dispositivo virtual e log real do guest.
   Adicionar testes para timeouts, desconexão, porta sem dispositivo,
   descritores inválidos e múltiplos dispositivos; não aceitar apenas
   compilação do HCD.
5. Só então validar em USB 2.0 e USB 3.x físicos, em mais de um chipset.

O trabalho antigo de HCD que não passou nos critérios não deve ser descrito
como driver completo. Consulte os patches e o registro de estado para saber
quais partes são preparatórias e quais foram efetivamente testadas.

## Fase 7 — shell, Python e compiladores

Fazer a integração em camadas, não tentar portar todo um ambiente de uma vez:

1. **Shell:** validar primeiro o shell MINIX existente e suas funções básicas
   no terminal da fase 2. Depois decidir se é necessário portar outro shell;
   validar parser, pipelines, redirecionamento, sinais, jobs e scripts.
2. **Comandos GiroTron:** manter comandos HDC (`learn`, `recall`,
   `memstatus`) como programas/serviços de usuário, com erros explícitos e
   documentação. Não os confundir com recursos do kernel.
3. **Python:** TinyPy 1.1 é o runtime pequeno documentado no projeto, opcional
   e distinto do CPython. Fixar versão, módulos suportados, limites e testes.
   Se CPython for necessário, verificar primeiro compatibilidade da versão
   com i386/MINIX, libc, pthreads, sistema de build e dependências; estimar
   memória e armazenamento antes de iniciar o port.
4. **Compiladores:** o cross-toolchain atual constrói o MINIX fora do sistema
   alvo. Para um compilador nativo, portar primeiro o compilador C e binutils
   adequados ao alvo, depois headers/libs e `make`, e só então outros
   compiladores. Medir a memória e o espaço temporário requeridos no pendrive.
5. **SDK reproduzível:** empacotar headers, bibliotecas, compiladores, fontes,
   patches e scripts de build com versões fixas; validar um “hello world”,
   um programa com IPC e a recompilação de um pequeno utilitário dentro do
   MINIX antes de anunciar autodesenvolvimento.

## Ordem recomendada e marcos de saída

1. **M1 — Boot controlado:** repetir a candidata em QEMU, preservar log,
   hash e capturas.
2. **M2 — Console sem travar:** causa identificada, implementação escolhida,
   abrir/usar/sair/retornar sem perder a GUI.
3. **M3 — Hardware inicial:** boot físico da candidata, vídeo e entrada
   testados; publicar limitações por modelo de máquina.
4. **M4 — Distribuição live:** pacotes e serviços mínimos definidos, avisos e
   licenças inventariados, build repetível sem sobrescrever imagens.
5. **M5 — Persistência:** escolher A/B/C e demonstrar dados preservados após
   desligamento, com testes de erro e recuperação.
6. **M6 — Periféricos USB:** drivers host e classe necessários testados
   independentemente do boot BIOS.
7. **M7 — Ambiente de desenvolvimento:** shell confiável, Python escolhido,
   SDK e compilação nativa validados.
8. **M8 — Suporte publicado:** matriz de hardware, requisitos mínimos,
   procedimento de recuperação, documentação de instalação e critérios de
   atualização.

Não declarar uma fase concluída por inferência. Cada marco precisa de um
artefato reproduzível e evidência correspondente.

## Referências internas e upstream

- [README do GiroTron](./README.md): build, imagem, serviços e limitações já
  conhecidas.
- [Estado de continuação](./CONTINUAR-PROJETO.md): histórico técnico e
  resultados de testes.
- [Gerador da imagem RAM-root](./Build-GiroTron-RAMRoot-Image.sh).
- [Configuração de boot e serviços](./minix/releasetools/girotron_x86.rc).
- [Patches MINIX do projeto](./minix/patches/).
- [Código do desktop e console](./minix/commands/girotron/).
- [MINIX 3 upstream](https://github.com/Stichting-MINIX-Research-Foundation/minix).
- [Especificações USB](https://www.usb.org/documents).

Antes de atualizar o checkout, confirme a versão upstream, a licença dos
componentes e a compatibilidade de cada patch. Preserve as alterações locais
e valide qualquer atualização numa cópia de trabalho identificada, sem
substituir a árvore em uso.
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