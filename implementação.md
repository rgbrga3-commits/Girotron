# Implementação — registo de pedidos e estado

## PAE-only v2 — 2026-12-06 15:39 -03:00

- [x] Corrigido e validado o hunk
  `minix/patches/minix-3.3.0-pae-vm-ondemand-boot.patch`: somente segmentos
  limpos usam alocacao sob demanda; segmentos de arquivo continuam
  pre-alocados.
- [x] `Build-GiroTron-15b-Final-Image.sh` registra o patch no manifesto pelo
  alias `PAE_VM_ONDEMAND_BOOT_PATCH` (linha 129).
- [x] Candidata PAE-only v2 compilada a partir da referencia; hash
  `2977826b8a6bc6e6a55215cce38d1d4484094dffad35c1a19732368d4fd493bb`.
- [ ] Aprovacao PAE pendente: dois boots visiveis da candidata nao mostraram a
  interface (um QMP desconectou aos 345 s; o outro terminou com tela preta aos
  277 s). A imagem canonica intacta tambem terminou com tela preta aos 287 s
  no mesmo perfil QEMU, por isso o modo de video/boot do emulador ainda precisa
  ser isolado. Nenhuma etapa AVX foi iniciada.
- [x] Os testes respeitaram o limite maximo de 360 s; a base canonica nao foi
  alterada. Detalhes, manifests e capturas estao em
  [`pae.md`](./pae.md) e
  [`inventario-base-hid-proof.md`](./inventario-base-hid-proof.md).
- [x] Diagnostico adicional conforme o criterio de tela preta: com VGA padrao,
  a candidata mostrou VBE `0x17a` (`1280x800x32`, `0xfd000000`, stride 5120)
  aos 20 s e ficou preta aos 50/80 s. O teste foi invalidado e fechado aos
  111 s, depois de mais de um minuto sem interface. Rastreio capturou
  `CR2=0`, `CR3=0x3fd81000`, `CR4=0x6b0`, CPL3; QMP nao forneceu `info mem`/`info
  tlb`. A referencia tambem nao mostrou desktop com VGA padrao.

## Referência canônica e correção de URBs interrupt — 2026-12-06 10:13 -03:00

- [x] A referência única para futuras implementações passa a ser
  [`girotron-15b-hid-proof-ohci-interrupt-idle-v1.img`](./_tools/downloads/girotron-15b-hid-proof-ohci-interrupt-idle-v1.img),
  SHA-256 `5f1fe42df4e053a5caa4a178fb15feba0a7e71cce537de5f303fe9b815afc1c9`.
- [x] Inventário atualizado em
  [`inventario-base-hid-proof.md`](./inventario-base-hid-proof.md), incluindo
  o manifesto, hashes dos módulos, BOOT.CFG, fontes integrados e limites de
  evidência.
- [x] Builders atualizados para exigir a nova base e preservar seu BOOT.CFG:
  `Build-GiroTron-15b-Final-Image.sh` linhas 8-9,
  `_tools/Build-GiroTron-15b-UsbDrivers-Image.sh` linhas 25-26 e
  `_tools/Build-GiroTron-15b-SYS-AI-v13-Safe-XHCI.sh` linhas 4-7.
- [x] README e `limites.md` apontam agora para esta mesma imagem.
- [x] O usuário confirmou que testou e que a imagem funciona. O runner QEMU
  executado nesta sessão marcou `visible_boot_test=FAIL` por falta de
  marcadores de boot/desktop, embora QEMU tenha permanecido ativo; essa saída
  é registrada como inconclusiva, não como PASS ou refutação do teste manual.
- A base deriva de
  `girotron-15b-uiW-smp-final-4cpu-ohci-yield-poll-hid-proof-4cpu.img`;
  preservou o BOOT.CFG e alterou os módulos `KERNEL`, `MOD06_MEMORY` e
  `MOD09_VM`. O manifesto registra OHCI/HCD core como fontes integrados.
- Esta imagem não habilita PAE ou AVX: o manifesto lista somente `smp`.

## Continuação da análise da uiT — 2026-12-02

> Este ficheiro preserva o diário de alterações anteriores. Para o estado
> vigente, a base R46, os limites e a separação de imagens, consulte
> [limites.md](./limites.md). Itens `[x]` ou testes de host abaixo não provam,
> por si só, que o recurso está presente ou validado na R46.

Relato: `girotron-15b-uiT-key1-20261202.img` inicia, mas o Eolita não monta
volumes FAT/NTFS. A restrição de não alterar o boot foi mantida.

- [x] `eolite_scan_sources()` deixou de parar após a primeira varredura; a
      adição de fontes elimina duplicatas e `eolite_refresh()` procura unidades
      novamente, inclusive após F5. Isso cobre nós de disco publicados depois
      da abertura do Eolita.
- [x] A mensagem de falha de montagem agora preserva separadamente os códigos
      de FAT e NTFS (`FAT=<n> NTFS=<n>`).
- [x] Os três objetos (`girotron_ntfs.c`, `girotron_desktop.c`,
      `girotron_fat.c`) compilaram com o compilador MINIX. O script de validação
      estrita parou por seis avisos preexistentes em outras linhas do desktop;
      nenhum deles está nas alterações desta ronda.
- [x] `_tools/Test-GiroTron-Fat32.sh` terminou em `FAT32_TESTES_OK`; este teste
      valida a biblioteca FAT no host, não a montagem na máquina física.
- [x] O carve da uiT original encontrou a mensagem antiga
      `%s: FAT nem NTFS (%d)`, anterior à alteração do Eolita.
- [ ] Testar o código atualizado na máquina física com FAT e NTFS e recolher
      os códigos de erro se a montagem falhar.

A primeira tentativa de build foi descartada porque o construtor também
alterava `girotron_usb_experimental` no registro de boot. Depois de criar o
modo `--preserve-boot-config`, foi gerada a candidata
`_tools/downloads/girotron-15b-uiU-eolite-rescan-20261202.img` (185597952
bytes; SHA-256
`6a192ff1f88841b361c3b518860d72947393d2cbfaee13031920c6f1246a4e45`). O
`BOOT.CFG` foi comparado byte a byte com a uiT, o build ID permaneceu igual e
o módulo extraído contém as mensagens novas do Eolita. A uiT original e os
arquivos de boot foram preservados. Ainda falta testar montagem FAT/NTFS na
máquina física. A pasta do projeto não é um repositório Git, portanto não foi
criado commit.

## 2026-12-02 20:10:00 -03:00 (Windows) — imagem uiR: pkgin + cursor, sem tocar no boot e com o inet só manual

Pedido: nova imagem **sem mexer no boot**; **retirar o arranque automático do
inet** (o `ping` tem de reportar que está desativado e o "nunca ativar no boot
nem automaticamente" fica escrito em arquivo); passar **HTTP/gzip/tar/pkgin** e
o **cursor** para a imagem nova; **Eolita intacto** (também não montou disco).

### Imagem

- `_tools/downloads/girotron-15b-uiR-key1-20261202.img`, **185597952 bytes**,
  SHA-256 `7c6b9b512af02dafa0666d10d0f68d4c9af218593c12668123468f9923932aac`,
  `EXIT=0`. Construída por `_tools/tmp-build-uiR-image.sh` (mesmo caminho e base
  da uiO: `GIROTRON_IMGRD_COMPRESSED=1`, base
  `girotron-15b-restauracao-base-20261118.img`).

### Boot: não foi tocado

- [x] `replace_girotron_ramroot: boot config record updated to **2044 bytes**` —
      o **mesmo tamanho** do registo da uiO. O `rc`, o boot monitor e a lista de
      módulos são os ficheiros que construíram a uiO (não houve alteração).
- [x] O sufixo do `Build ID` mudou (`20261202-b7985ec9` contra
      `20261202-935ec79d`) **só porque o `mod06_memory` mudou de tamanho**
      (84778536 contra 84700832 bytes): é o binário novo dentro da raiz MFS, não
      uma mudança no arranque.

### inet: arranque automático fora, dito em três sítios

- [x] **Código**: o arranque automático que a uiQ tinha foi removido. Um `grep`
      por `net_activate()` mostra só os **três caminhos manuais**: comando
      `inet`/`rede` no terminal, **ATIVAR INET** no modal de drivers
      (`CTRL+ALT+U`) e o modal **REDE** (`CTRL+ALT+N`).
- [x] **`ping` reporta**: imprime
      `rede: arranque automatico do inet DESATIVADO por politica -- arranca a
      pedido: \`inet\` (ou \`rede\`) no terminal, ou CTRL+ALT+U > ATIVAR INET` e
      repete a nota no relatório/MSX quando não há resposta.
- [x] **Em arquivo**: nova regra **R7 do `PROCEDIMENTO-GERAL.md`** — "O inet
      **nunca** arranca no boot nem automaticamente", com os caminhos
      permitidos, a proibição de reintroduzir o automatismo "só para testar" e a
      referência ao incidente (não-arranque da uiQ / "CPU reset" do inet em
      ui8/ui9/ui13).

### O que entrou (e o que ficou de fora, por ordem)

- [x] **HTTP + gzip + tar + pkgin**: os quatro módulos voltaram do arquivo, o
      `Makefile` voltou a tê-los e o **link levou os nove objetos**
      (`girotron.o girotron_ipc_client.o girotron_desktop.o girotron_fat.o
      girotron_ntfs.o girotron_http.o girotron_inflate.o girotron_tar.o
      girotron_pkg.o`). `usr/bin/girotron` = **634581 bytes** e as cadeias novas
      estão lá ("pkgin embutido", a nota do inet, o código gzip).
- [x] **Cursor**: voltou a ser o **último** a desenhar (por cima de janelas,
      balões e modais). O resto do rato ficou como estava na uiO (o clique não
      atravessa os modais) — só o que foi pedido.
- [x] O `pkgin` do terminal usa o gestor embutido e avisa que a rede é manual
      (`rede: se estiver desligada, corra \`inet\` primeiro`).
- [ ] **Não** entraram: a correção FAT32 (**Eolita intacto**, como pedido), a
      sonda de 64 bytes, o clique através dos modais e o `/etc/hosts` do build.

### Prova em QEMU (a própria uiR)

- [x] A imagem arranca: desktop a 1024x768, eventos de rato a chegar
      (`M PCKBD:35`), `CTRL+ALT+DEL` abre «REINICIAR O SISTEMA?» e a **seta do
      rato aparece por cima do modal** — capturas `uiQ-desktop.png`,
      `uiQ-modal.png`, `uiQ-cursor-sobre-modal.png` (o verificador
      `_tools/arquivo-uiQ/uiQ_visual_check.py` aplicado à uiR, por isso os nomes
      dos ficheiros continuam `uiQ-*`).

### Pendente

- [ ] Arranque no HP (é a prova que decidiu o abandono da uiQ).
- [ ] `pkgin` no hardware contra um servidor HTTP local, depois de `inet` manual.
- [ ] `ping` no hardware: deve dizer que o arranque automático está desativado e
      depois (com `inet`) responder ao IP.
- [ ] Escrever FAT32/NTFS no HP continua por provar (o Eolita ficou intacto).
## 2026-12-02 23:10:00 -03:00 (Windows) — reversão para a base uiO (boot até ao primeiro frame + Eolita)

Pedido: reverter **todo o sistema de inicialização (do boot até ao primeiro
frame da interface)** e o **Eolita** para o estado da
`girotron-15b-uiO-key1-20261201.img`; a uiO passa a ser a base. Motivo: a
imagem uiQ não arrancou no hardware.

### O que foi revertido (ficheiro a ficheiro)

| Ficheiro | Antes (uiQ) | Agora | Estado |
|---|---|---|---|
| `girotron_fat.c` | 95446 | **91763** | `chain_trim`, a recuperação do `gfat_write` e o `fsinfo_save` no `gfat_unmount` foram removidos |
| `girotron_desktop.c` | 440985 | **439387** | sonda com 32 bytes, cursor desenhado antes dos modais, clique engolido pela caixa MSX, `pkgin` "não instalado", INET só manual |
| `Makefile` | 228 | **160** | só os cinco fontes da uiO |
| `girotron_http.*`, `girotron_inflate.*`, `girotron_tar.*`, `girotron_pkg.*` | 8 ficheiros | **0** | removidos (arquivados, ver abaixo) |
| `_tools/Build-GiroTron-15b-UsbDrivers-Image.sh` | — | — | sincronização dos oito ficheiros retirada |
| `Build-GiroTron-RAMRoot-Image.sh` | — | — | o *staging* de `/etc/hosts` foi retirado |

Verificação de que ficou no estado da **ronda uiO** (e não num estado mais
antigo): `key_sim_guard` = **0** ocorrências (a janela que a uiO reverteu),
`EOLITE_SOURCES_MAX 24` presente, `gntfs_dir_find` presente (5 chamadas),
`gfat_sync(&eolite_volumes` presente (3 chamadas), `draw_cursor()` com **uma**
chamada no desenho — exactamente como na uiO.

### Verificação por reconstrução (a árvore é a da uiO)

- [x] Build de verificação feito para `/tmp` (sem criar artefacto em
      `_tools/downloads`): `EXIT=0` e
      **`Boot menu Build ID: 20261202-935ec79d`** — o **mesmo sufixo de
      conteúdo** que a uiO (`935ec79d`). É a configuração de arranque (núcleo,
      módulos, rc) a coincidir em conteúdo.
- [x] `mod06_memory` = 84700952 bytes contra 84700832 da uiO (**+120 bytes**):
      é a variação que o próprio registo da uiO documentou — a raiz MFS é
      recriada em cada build e leva datas, por isso o módulo recompressado muda
      uns bytes.
- [x] **O binário não é byte-idêntico**, e isso tem de ficar escrito: 468133
      bytes / `d7acdcc7…` (compilação fresca) contra **429132 bytes /
      `a8546b8d66e88ebab36fb72db66d9bbc36857374b8b901a62a7da215a650bd86`**
      (extraído agora da própria imagem uiO com
      `_tools/Carve-GiroTron-Eolita.py`). Causa encontrada: o log da build da
      uiO **não tem linha de compilação do comando `girotron`** (só "Using
      explicit GiroTron source override"), ou seja, o binário dessa imagem veio
      de um objecto compilado antes — não é comparável com uma compilação
      fresca. Não se conclui daqui nem igualdade nem diferença de código.

### Arquivo (nada se perdeu)

`_tools/arquivo-uiQ/` guarda o estado da ronda uiQ: os quatro módulos novos, o
`girotron_desktop.c` e o `girotron_fat.c` dessa ronda, o `Makefile`, os dois
scripts de build, os testes (gzip, tar, HTTP, pkgin, consistência FAT,
antes/depois), o `uiQ_visual_check.py` e a imagem falhada
`girotron-15b-uiQ-key1-20261202-NAO-ARRANCOU.img` — que saiu de
`_tools/downloads` para não ser gravada por engano.

### Estado actual

- `_tools/downloads`: só as imagens anteriores; a **uiO**
  (`ddb4a613b4b03180d57f80202d536b60af39a6b8d37476d32be1ecd0b55a9c78`) é a
  base.
- `_tools`: voltou a ter só os scripts que existiam antes
  (`Test-Girotron-Fat32.sh`, `Test-Girotron-Ntfs*.sh`, `Test-GiroTron-*`).
- Árvore de código: no estado que o registo da uiO descreve.

### Pendente

- [ ] Uma imagem nova a partir desta árvore, se for pedida (não foi criada por
      ordem: a base é a uiO).
- [ ] Perceber porque a uiQ não arrancou. Suspeita principal: o **arranque
      automático da rede no primeiro frame** — o próprio rc documenta um "CPU
      reset" do inet durante o arranque (ui8/ui9/ui13). O resto das alterações
      (HTTP/gzip/tar/pkgin, cursor, correção FAT) não corre no arranque.
- [ ] Quando se quiser retomar o pkgin/FAT32, o código está em
      `_tools/arquivo-uiQ/` e pode voltar com um `cp`.
## 2026-12-02 21:05:00 -03:00 (Windows) — imagem uiQ: FAT32 corrigido, sonda de 64, pkgin embutido, rato por cima

Pedido: construir já a imagem com o FAT32 corrigido + sonda de 64 bytes + pkgin
embutido; ver o que falta para o `ping` funcionar e corrigir; deixar o rato
sempre por cima de tudo (janelas e modais), com clique e arrastar-e-soltar.

### Imagem

- [x] `_tools/downloads/girotron-15b-uiQ-key1-20261202.img`,
      **185597952 bytes**, SHA-256
      `c5166e1cc2d19feea24250d128e4ca064ef5ebd9b0179ce72bb5061e8394c013`,
      `Build ID` do menu `20261202-fea11a99`, `EXIT=0`.
- [x] Construída por `_tools/tmp-build-uiQ-image.sh` (mesmo caminho da uiL/uiO:
      `GIROTRON_IMGRD_COMPRESSED=1`, `GIROTRON_KEY_SIM_MODE=1` por omissão,
      base `_tools/test-results/girotron-15b-restauracao-base-20261118.img`).
- [x] `_tools/Build-GiroTron-15b-UsbDrivers-Image.sh` passou a sincronizar os
      oito ficheiros novos (`girotron_http.*`, `girotron_inflate.*`,
      `girotron_tar.*`, `girotron_pkg.*`). Sem isso o `copy_missing_tree` não os
      substituía e o `Makefile` sincronizado apontava para ficheiros que ficavam
      com a versão antiga na árvore.
- [x] O build compilou e ligou mesmo: `girotron_fat.c` (correção do FAT32),
      `girotron_desktop.c` (sonda de 64 + rato), `girotron_http.c`,
      `girotron_inflate.c`, `girotron_tar.c`, `girotron_pkg.c`;
      `usr/bin/girotron` = **635057 bytes** (era 429132) e as cadeias novas lá
      dentro ("pkgin embutido", "rede: arranque automatico pedido").

### `ping` — o que faltava (corrigido)

1. **Não havia `/etc/hosts`** — nem na imagem, nem no fonte MINIX. O
   `ping <nome>` resolve por esse ficheiro (`ping_hosts_lookup`), por isso um
   nome **nunca** resolvia: só IPs. O build passa a pôr
   `127.0.0.1 localhost` + exemplos comentados.
2. **A rede nunca arrancava sozinha.** O `net_activate()` só corria pelo modal
   de drivers (ATIVAR INET), pelo modal de rede e pelo comando `inet`; o rc
   dizia "quem a arranca é o desktop". Agora, **depois do primeiro frame**, se
   `/etc/girotron-net-enable` existir e não houver estado nem lock, o desktop
   chama `net_activate()` **uma vez** (faz fork; a interface não espera).
- Nota dita por inteiro: o `ping` do GiroTron mede **TCP**, não ICMP (o inet do
  MINIX não expõe ICMP). Uma porta fechada conta como resposta — é o que
  distingue "máquina viva" de "sem resposta".

### Rato sempre por cima (corrigido)

- [x] O `draw_cursor()` era chamado **antes** dos modais (`draw_restart_modal`,
      `draw_drivers_modal`, `draw_netcfg_modal`, `draw_msx_box`): os modais
      passavam-lhe por cima e o rato "desaparecia". Passou a ser **o último** a
      desenhar.
- [x] `handle_click()` engolia o clique **todo** com a caixa MSX aberta
      (`return`). Agora só o botão OK é consumido; o resto do clique segue para
      as janelas e para o dock — arrastar janelas, marcar ficheiros e usar o
      dock continuam a funcionar com uma caixa aberta.

### Prova em QEMU (a própria imagem uiQ)

- [x] Novo `_tools/tests/uiQ_visual_check.py`: arranca a imagem
      (`-machine pc` para haver PS/2), injeta o rato por QMP e tira capturas PNG
      (PPM→PNG sem dependências).
- [x] Desktop abre a 1024x768 e os eventos de rato chegam (`M PCKBD:35` no
      rodapé).
- [x] `CTRL+ALT+DEL` abre o modal "REINICIAR O SISTEMA?" e **a seta do rato
      aparece desenhada POR CIMA do modal** —
      `uiQ-cursor-sobre-modal.png`. Era exactamente isto que falhava.
- Capturas: `uiQ-desktop.png`, `uiQ-modal.png`, `uiQ-cursor-sobre-modal.png`.
  As `uiQ-submenu.png`/`uiQ-arrasto.png` **não** demonstram clique/arrasto: a
  coreografia de movimentos relativos do PS/2 por QMP desalinhou-se (o cursor
  não chegou onde devia). Fica dito para ninguém ler mais do que as imagens
  provam.

### Pendente

- [ ] Clique e arrastar-e-soltar **no hardware** (o QEMU não foi conclusivo; o
      código do clique/arrasto não foi alterado).
- [ ] `ping` no HP com um IP da rede: se não responder, o
      `/var/run/girotron-net.log` diz onde parou (driver, inet ou dhcpd).
- [ ] Escrita FAT32/NTFS no HP com `chkdsk` a seguir (a prova do `fsck` é no
      host).
- [ ] `pkgin` contra um servidor HTTP local, no QEMU e no HP.
## 2026-12-02 19:40:00 -03:00 (Windows) — pkgin com internet: HTTP + gzip + tar + gestor de pacotes, implementados e provados

Pedido: portar/implementar tudo o que faltava para o `pkgin` funcionar na
internet — cliente HTTP, `tar`/`gzip`, `pkg_install`/`pkgin` e `sqlite`.

### O que ficou implementado (código novo, todo no binário `girotron`)

- [x] **`girotron_http.c/.h`** — cliente HTTP/1.0 sobre sockets POSIX: `GET`,
      cabecalho `Host`, `Content-Length`, `Transfer-Encoding: chunked`,
      redireccionamentos (ate 5, com a porta preservada), tempo limite de 20 s
      por leitura, mensagens de erro legiveis. **`https://` e recusado com o
      motivo dito** ("precisa de TLS e esta imagem so tem http") em vez de falhar
      em silencio.
- [x] **`girotron_inflate.c/.h`** — descompressor **gzip/DEFLATE escrito de
      raiz** (RFC 1951 e 1952): blocos stored/fixos/dinamicos, arvores
      canonicas, janela de 32K, verificacao de CRC32 e ISIZE. Buffer que cresce
      sozinho.
- [x] **`girotron_tar.c/.h`** — leitor/extractor **ustar e GNU**: prefixo,
      nome longo GNU (`L`), cabecalhos pax ignorados, pastas, ficheiros,
      symlinks, checksum validado, nomes normalizados (`./`) e **recusa de
      caminhos absolutos e `..`** (um pacote nao escolhe onde escrever).
- [x] **`girotron_pkg.c/.h`** — gestor de pacotes embutido:
      `update`, `list`, `search`, `install`, `remove`, `installed`; instala em
      `/usr/pkg`, guarda o registo do que entrou em
      `/usr/pkg/pkgin/instalados/<nome>` e o indice em
      `/usr/pkg/pkgin/indice.txt`; configuracao em
      `/etc/girotron/pkgin.conf` (`repositorio http://…`, `prefixo …`).
- [x] **Integracao**: `Makefile` do comando com os quatro fontes novos; o
      comando `pkgin` do terminal deixou de responder "nao esta instalado" e
      passa a correr `gpkgin_main()` quando nao existe pkgin externo (corre no
      processo filho do console, por isso a espera da rede nao congela o ecra).

### Provas (host Linux/WSL, tudo com `-Wall -Wextra -Werror`)

- [x] **`_tools/Test-Girotron-Inflate.sh`** — 12 casos (vazio, 13 bytes,
      152 KB de texto repetido, 300 KB binario; niveis 1, 6 e 9) contra o `gzip`
      real: **`INFLATE_TESTES_OK`**.
- [x] **`_tools/Test-Girotron-Tar.sh`** — arvore com pastas, acentos, ficheiro
      de 200 KB e symlink: `diff -r` **sem diferencas**; pacote hostil com
      `../fuga.txt` **recusado** e nada escrito fora do destino:
      **`TAR_TESTES_OK`**.
- [x] **`_tools/Test-Girotron-Http.sh`** — contra um servidor local: ficheiro
      normal, **302** (a porta mantem-se), **chunked**, **404 falha** e o
      ficheiro a meio e apagado, **https recusado**: **`HTTP_TESTES_OK`**.
- [x] **`_tools/Test-Girotron-Pkgin.sh`** — repositorio local com `indice.txt`
      e um pacote `.tgz`: `update` → `list` → `install` (ficheiros em
      `bin/ola` e `share/ola/dados.txt`) → `installed` → `remove` (tudo
      apagado, registo incluido): **`PKG_TESTES_OK`**.
- [x] **`_tools/Test-Girotron-Internet.sh`** corre os quatro e da
      **`INTERNET_TESTES_OK`**.
- [x] Sem regressao: `FAT32_CONSISTENCIA_OK`, `FAT32_TESTES_OK` e
      `NTFS_TESTES_OK` continuam a passar depois destas mudancas.

### Decisoes ditas por inteiro (para nao haver promessas falsas)

- **Nao se portou o SQLite nem o pkgin do pkgsrc.** O pkgin verdadeiro precisa
  de SQLite e de um **repositorio binario MINIX**, que nao existe em lado
  nenhum. O que existe — e o que este gestor usa — e o **formato de pacote do
  pkgsrc** (`.tgz` = tar+gzip). O ciclo de vida e o mesmo (`update`, `install`,
  `remove`), sem base de dados: o indice e texto.
- **So `http://`.** Sem TLS nao ha acesso ao repositorio oficial do pkgsrc
  (so HTTPS): é preciso um espelho HTTP ou um servidor local.
- **So gzip.** `bzip2`/`xz` (pacotes `.tbz`/`.txz`) **nao** estao feitos.
- **Nao corre os `+INSTALL`** dos pacotes, nem resolve dependencias. Cada saida
  do `install` diz isso mesmo.

### Como se usa no GiroTron

```
printf 'repositorio http://192.168.1.10/pacotes\n' > /etc/girotron/pkgin.conf
pkgin update
pkgin list
pkgin install nome
```

O indice (`indice.txt` no repositorio) tem uma linha por pacote:
`nome versao tamanho ficheiro`.

### Pendente

- [ ] Build MINIX da imagem: os quatro modulos compilam no host com
      `-Wall -Wextra -Werror`, mas o `girotron_desktop.c` (que agora inclui
      `girotron_pkg.h`) so se confirma no build.
- [ ] No QEMU: subir um servidor HTTP local e ver `pkgin install` a funcionar no
      terminal do GiroTron (sem depender da internet).
- [ ] Teste no HP com um espelho HTTP na rede local.
- [ ] `bzip2`/`xz` e dependencias de pacotes ficam para depois, se forem
      precisos.
## 2026-12-02 17:10:00 -03:00 (Windows) — FAT32: a causa do scandisk, encontrada e provada; NTFS escreve; pkgin: o que falta

Pedido: (1) sonda — subir os sete campos de 32 para 64 bytes; (2) encontrar a
lógica correta de gravação em FAT32/NTFS (o FAT32 "deixava corrompido" e o
Windows pedia scandisk; o NTFS "ainda não escreve"); (3) pôr o `pkgin`
(bootstrap) a funcionar dentro do GiroTron — baixar e executar.

### 1. Sonda: feito

- [x] `sonda_services_t` (`girotron_desktop.c`): os sete campos passaram de
      `char x[32]` a `char x[64]`.
- [x] `compact_service_status()` passou a reconhecer o prefixo `procurando`
      (além de `aguardando`, `ativo`, `iniciando`, `desativado`,
      `tempo esgotado`, `indisponivel…`). Era o que faltava para o VEREDICTO
      não imprimir o texto cru cortado (`procurando pendrive com partica`).

### 2. FAT32: a causa do scandisk estava na gravação interrompida

Sintoma reproduzido no host: uma gravação que falha a meio (volume cheio,
EIO ou direntório a recusar o tamanho) **deixava clusters alocados que nenhum
ficheiro referencia** e o tamanho do direntório a apontar para uma cadeia
maior. É exactamente o que o `chkdsk`/scandisk "repara":

```
/GRANDE.BIN
  File size is 48758784 bytes, cluster chain length is > 48758784 bytes.
Free cluster summary wrong (0 vs. really 1013)
```

Correções em `minix/commands/girotron/girotron_fat.c`:

- [x] **`chain_trim()`** (nova): corta uma cadeia nos primeiros N clusters e
      devolve o resto à FAT (0 = liberta a cadeia toda).
- [x] **`gfat_write()`**: em qualquer erro — e também quando o direntório recusa
      o tamanho — o que o disco aceitou fica com tamanho declarado e a cauda da
      cadeia volta à FAT (`goto fail` → `chain_trim` → `dirent_update`). Regra:
      **nunca** clusters órfãos, **nunca** tamanho > cadeia. O que não cabe é
      rejeitado, não "meio gravado".
- [x] **`gfat_unmount()`**: faz `fsinfo_save()` se o volume é gravável (quem se
      esquecer do `gfat_sync` já não deixa a contagem de livres velha no FSInfo —
      outro motivo de "volume sujo" para o Windows).

Provas (o juiz é o `fsck.vfat`, como nos testes que já existiam):

- [x] **Novo teste**: `_tools/Test-Girotron-Fat32-Consistencia.sh` +
      `_tools/tests/girotron_fat_write_consistency.c` +
      `_tools/tests/poke_fat_orphan.py`.
      Resultado: `FAT32_CONSISTENCIA_OK` em FAT32 (64 MB) e FAT16 (32 MB),
      20 verificações por volume, **fsck sem erros** com dois ficheiros
      parciais deixados de propósito no disco (um por append, outro por
      enchimento até ao ENOSPC), e os bytes aceites lidos de volta e
      comparados.
- [x] **Controlo negativo** (para não enganar ninguém): injecta-se um cluster
      órfão numa imagem vazia e o `fsck.fat` acusa
      `Reclaimed 1 unused cluster` → o juiz vê o defeito.
- [x] **Antes/depois** (`_tools/_prova_antes_depois.sh`): o mesmo teste contra o
      código antigo (os `goto fail;` trocados pelo `return` original) produz
      exactamente as duas queixas do Windows acima; com a correção, o volume
      fica limpo.
- [x] **Sem regressão**: `_tools/Test-Girotron-Fat32.sh` → `FAT32_TESTES_OK`
      (FAT12/16/32, espelho da FAT, volumes formatados pelo GiroTron, leitura
      pelo mtools).
- [ ] O que isto **não** prova: um volume já estragado continua estragado
      (repara-se com `chkdsk /f` no Windows). O `chkdsk` é mais exigente do que
      o `fsck.vfat`; se voltar a pedir scandisk, a mensagem exacta do `chkdsk`
      tem de vir na próxima sonda.

### 3. NTFS: a biblioteca escreve (provado); falta a prova no hardware

- [x] `_tools/Test-Girotron-Ntfs.sh` → `NTFS_TESTE_OK` + `NTFS_TESTES_OK`:
      `gntfs_mount_rw` + `gntfs_write_file` (criar, acrescentar, substituir;
      atributos residentes e non-residentes; pastas) validados por
      `ntfsls`/`ntfscat`/`ntfsfix`, e um volume com o flag *dirty* é recusado
      com motivo legível.
- [x] O caminho da interface está completo: `eolite_write_block()` →
      `gntfs_write_file()`; F8 → `eolite_ntfs_request_write()` →
      `gntfs_mount_rw()`; `eolite_mkdir_at()` → `gntfs_create_dir()`. Sem F8 a
      resposta é `-EROFS` com a mensagem "volume em somente leitura: premir F8".
- [ ] Na máquina real "não escreve" só pode ser: (a) F8 não premido; (b) F8
      recusado com motivo (flag *dirty* no `$Volume`, `$Bitmap` ilegível);
      (c) `open(O_RDWR)` do dispositivo falhou (driver só-leitura). A barra de
      mensagens diz qual — e, para não se perder, o próximo passo é escrever esse
      resultado em `/var/run/girotron-eolite.log` (pendente, ver abaixo).

### 4. pkgin: o que é preciso (e o que não existe)

Factos verificados na árvore: **não há** cliente HTTP (`wget`/`ftp`/`curl`),
**não há** `tar`/`gzip`/`bzip2`/`xz`, **não há** `pkg_install`/`pkgin` nem
`sqlite`, e o pkgsrc **não publica binários para MINIX**. O que já existe é a
pilha TCP: o `inet`+`lwIP`+drivers ethernet são construídos para a imagem
(`Build-GiroTron-RAMRoot-Image.sh`, "Rede universal"). Sem TLS não há acesso ao
repositório oficial do pkgsrc, que é só HTTPS.

Plano em três fases, por ordem de dependência:

1. **Buscar** (a peça que o operador pediu primeiro: "baixar"): um
   `girotron-fetch` sobre sockets (HTTP GET) + comando `baixar <url> <ficheiro>`
   no terminal; testável no QEMU contra um servidor local, sem TLS.
2. **Desempacotar**: `tar` + `gzip`/`xz` para os pacotes binários.
3. **pkgin**: precisa de um repositório de pacotes MINIX — não existe; tem de
   ser construído (bootstrap do pkgsrc, horas de compilação) ou fornecido pelo
   operador como ficheiro.

- [ ] Nada disto entrou nesta ronda; fica o plano e a realidade dita por inteiro
      (prometer "pkgin a funcionar" sem repositório e sem TLS seria mentira).

### 5. Pendente (por esta ordem)

- [ ] Compilar e correr a imagem com estas alterações (o `girotron_fat.c`
      compila no host com `-Wall -Wextra -Werror` pelo teste novo; o
      `girotron_desktop.c` só se confirma no build MINIX).
- [ ] Registar em `/var/run/girotron-eolite.log` o resultado real de cada
      gravação (bytes, erro, motivo do NTFS) para a próxima sonda trazer a prova
      do que falha no hardware.
- [ ] Fase 1 do `pkgin`: `girotron-fetch` (HTTP GET) + `baixar` no terminal.
- [ ] Teste no HP: F8 num volume NTFS e copiar para FAT32, com o `chkdsk` a
      seguir para confirmar que já não pede scandisk.

## 2026-12-02 15:40:00 -03:00 (Windows) — `sonda-1.txt` é o arranque real da uiO

O operador confirmou a origem: **`sonda-1.txt` (02-12-2026 12:08:16, duas
amostras, +12 s) foi recolhida a correr a `girotron-15b-uiO-key1-20261201.img`
no computador real**. É, portanto, a sonda de referência da imagem que está
publicada para o pendrive (a `sonda.txt` das 22:06 de 01-12 é do arranque da
uiL, que já não existe em `_tools/downloads`).

- [x] O que a sonda da uiO prova no hardware real: menu → opção 1
      (`HDC USB auto 0xDA`, `girotron_usb_controller=ehci`); PCI ativo em 6 s;
      `at_wini`+`ahci` ativos em 8 s; desktop 1024x768 aberto e
      `kbdmux`+`mousemux` completos em 2 s; o relatório foi copiado para
      `/var/run/girotron-clipboard.txt` (18923 bytes) — a via de cópia do
      operador está viva.
- [x] Volume que o Eolita usa, confirmado gravável na uiO: `/dev/c0d0p0` NTFS
      `Reservado pelo Sistema` 499 MB, `/dev/c0d0p1` NTFS 348173 MB,
      `/dev/c0d0p2` **FAT32 `FATX` 525 MB**, `/dev/c0d0p3` NTFS `hd livre`
      127734 MB; escrita NTFS OK em `c0d0p0` (113230 clusters livres) e
      `c0d0p1`; `c0d1*` sem driver (ENXIO), como antes.
- [x] **Pendrive USB continua por enumerar na uiO** — igual à uiL: o `devmand`
      (pid 60) entra no ciclo de eventos e morre, `/var/run/girotron-usbd.started`
      nunca é criado, não há `/dev/usb_disk*` e a varredura termina em
      `usb_disks=0`. A uiO **não** regride nem corrige o USB; o item do pendrive
      no HP continua aberto.
- [x] Diferença entre as duas sondas = **momento da amostra**, não código.
      Aos 19 s o rc ainda tem `usb=procurando pendrive com particao HDC 0xDA` e
      `hdc-boot=aguardando particao HDC USB` (linhas 1593 e 1480 do
      `minix/releasetools/girotron_x86.rc`); aos 180 s passam a
      `aguardando disco HDC USB (180s/300s; vistos: 0)` (linhas 1653/1655 do
      mesmo ficheiro). O `girotron_x86.rc` não é tocado desde 01-12 16:18, antes
      das duas imagens. As três linhas `kill: N: No such process` do
      `rc-errors.log` da uiL **não** desapareceram por correção: a sonda da uiO
      foi tirada 19 s depois do arranque, antes das mortes que as geram.
- [x] **Defeito encontrado ao ler a sonda da uiO** (cosmético, no relatório):
      o VEREDICTO imprime o estado USB cortado a meio de uma palavra —
      `usbd nao esta ativo (procurando pendrive com partica)` em vez de
      `...particao HDC 0xDA`. Causa exata: `compact_service_status()`
      (`minix/commands/girotron/girotron_desktop.c`) reconhece `aguardando`,
      `ativo`, `iniciando`, `desativado`, `tempo esgotado` e `indisponivel…`,
      mas não `procurando …`; cai no `else` e copia o texto cru (41 caracteres)
      para `sonda_services_t.usb[32]`, que o `snprintf` corta em 31. O quadro de
      serviços mostra o texto completo porque usa `text[96]` — por isso a sonda
      aparece com as duas versões. Correção para uma imagem futura: reconhecer o
      prefixo `procurando` (→ `aguardando`) ou subir os sete campos de 32 para 64
      bytes. **Não se alterou código agora**: o projeto fica no estado da uiO,
      por ordem do operador.
- [ ] Guardar a prova dentro do projeto: copiar o `sonda-1.txt` do operador para
      `_tools/test-results/uiO-sonda-1.txt` (o registo não o faz por si, para
      não guardar uma cópia que não seja a original).

## 2026-12-02 15:20:00 -03:00 (Windows) — ronda uiP anulada: o projeto volta ao estado da uiO

Pedido do operador: **reverter o estado do projeto para
`girotron-15b-uiO-key1-20261201.img`** e não criar imagem nova.

- [x] Ronda `uiP` **anulada**: imagem (`girotron-15b-uiP-key1-20261202.img` e a
      respectiva *rawroot*), capturas/logs `_tools/test-results/uiP-*`, o disco
      de ensaio `girotron-fat32-disk.img`, o ELF extraído `uiP-eolita.elf` e as
      ferramentas do ensaio (`Make-GiroTron-Fat32-Disk.sh`,
      `Test-GiroTron-Eolita-Fat32-QEMU.py`, `_eolita_check.py`) foram removidos.
      A §5 que tinha sido acrescentada ao `EOLITA-FAT-NTFS.md` saiu com eles.
- [x] Nenhum ficheiro de código foi tocado nesta ronda — confirmado por
      `find minix/commands/girotron minix/servers/girotron
      sys/arch/i386/stand minix/releasetools -newermt 2026-12-02` (vazio).
      O projeto fica, portanto, no estado que gerou a uiO.
- [x] Prova de que esse estado é o da uiO: o ELF do `girotron` extraído da
      imagem `uiP` era **byte-idêntico** ao da `uiO`
      (`a8546b8d66e88ebab36fb72db66d9bbc36857374b8b901a62a7da215a650bd86`,
      429132 bytes) e o `Build ID` das duas tinha o mesmo sufixo de conteúdo
      (`935ec79d`).
- [x] Os três pontos do relatório do Eolita continuam no fonte (ver a entrada da
      uiO e o §13 do `PRINCIPIO-DA-INTERFACE.md`): `EOLITE_SOURCES_MAX 24`,
      `eolite_goto()` com `gntfs_dir_find()`/`gfat_lookup()` e
      `eolite_close_volume()` com `gfat_sync()`+`gfat_unmount()` / só
      `gntfs_unmount()`.
- [x] Estado de `_tools/downloads` verificado: a **uiO** está lá
      (01/12/2026 21:45, 185597952 bytes, SHA-256
      `ddb4a613b4b03180d57f80202d536b60af39a6b8d37476d32be1ecd0b55a9c78`) e as
      imagens **uiL e uiP já não existem** na pasta. Quem repetir os comandos do
      `EOLITA-FAT-NTFS.md` §4 deve usar a uiO: o Eolita das duas é o mesmo
      binário (`a8546b8d…bd86` na uiO).

## 2026-12-01 22:10:00 -03:00 (Windows) — uiO: reversão da janela de arranque e imagem para pendrive

Pedido: (1) anotar nas regras de interface que **nunca** se podem impedir as
teclas de navegação; (2) remover o bloqueio do `handle_key()`
(`KEY_SIM_GUARD_SECONDS`, `key_sim_guard_until`, `key_sim_ignored`);
(3) reverter o `GIROTRON_KEY_SIM_MODE` / helper de teclas ao estado original de
quando foi implementado; (4) criar uma imagem para testar no pendrive.

- [x] Regra escrita em **`PRINCIPIO-DA-INTERFACE.md` §13** ("As teclas de
      navegação nunca são impedidas"), com o histórico da janela revertida em
      §13.1. Fica ligada à §1 R3 do `PROCEDIMENTO-GERAL.md`.
- [x] Removido de `minix/commands/girotron/girotron_desktop.c`: o `#define
      KEY_SIM_GUARD_SECONDS 8`, as variáveis `key_sim_guard_until` e
      `key_sim_ignored`, o filtro no início de `handle_key()` e a
      inicialização em `girotron_desktop()`. Confirmado por contagem: **0**
      ocorrências de `key_sim_guard_until`/`KEY_SIM_GUARD_SECONDS`.
- [x] `sys/arch/i386/stand/lib/exec.c` revertido ao original: o hook é outra vez
      uma única chamada `girotron_key_sim(GIROTRON_KEY_SIM_MODE)` depois da
      carga dos módulos e antes do `vbe_commit()` — **sem** `wait_sec`, **sem**
      ciclo e **sem** o texto sobre atraso de 5 s.
- [x] `sys/arch/i386/stand/lib/girotron_keysim.S` não foi tocado (estado
      original): `1` injeta ENTER por INT 16h AH=05h; `2` drena até 8 teclas
      pendentes; `3` consome no máximo uma tecla já disponível.
- [x] Imagem `uiN` **descartada** (e o ficheiro da uiN ja nao existe em `_tools/downloads`) (não se usa nem se publica): a única diferença
      era a janela que violava a regra nova.
- [x] Imagem para o pendrive: `_tools/downloads/girotron-15b-uiO-key1-20261201.img`,
      SHA-256 `ddb4a613b4b03180d57f80202d536b60af39a6b8d37476d32be1ecd0b55a9c78`, `185597952` bytes, menu `default=1`
      (`GiroTron (VBE; HDC USB auto 0xDA)`), `timeout=60`. Construída com o
      mesmo processo e opcoes da uiL (a revisao do script mudou depois; ver a nota de reprodutibilidade abaixo): `GIROTRON_KEY_SIM_MODE=1`,
      `GIROTRON_IMGRD_COMPRESSED=1` e a referência
      `_tools/test-results/girotron-15b-restauracao-base-20261118.img`.
- [x] `girotron-15b-uiL-key1-20261201.img` **não foi alterada** (continua a ser
      a referência validada).
- [x] QEMU visível curto na uiO: menu com `Build ID 20261201-935ec79d` e a opção 1
      escolhida sozinha (o ENTER simulado fecha a contagem do menu), desktop a
      abrir (`_tools/test-results/uiO-visible.t030.png` e
      `uiO-visible.final.png`, `uiO-visible.serial.log`).
- [x] Comportamento da uiO = comportamento da uiL: o ENTER do carregador chega à
      interface e ativa a app do dock em foco (na uiL abriu o EOLITA; na uiO
      abriu o TERMINAL). É a consequência direta da regra §13 — a interface não
      pode bloquear teclas de navegação —, pelo que a neutralização, se for
      precisa, é uma escolha de construção do simulador:
      `GIROTRON_KEY_SIM_MODE=2` (drena) ou `3` (consome), ou `0` para desligar.
- [x] `_tools/Test-Girotron-Fat32.sh` na árvore revertida: `FAT32_TESTES_OK`; o teste host `_tools/tests/girotron_fat_metadata_fault.c` imprime FAT_DIRECTORY_BOUNDARIES_VISIBLE e FAT_METADATA_FAILURE_PROPAGATED
      (`_tools/test-results/uiO-fat32.log`).
- [x] **Reprodutibilidade, dita por inteiro**: a uiO **não** é bit-a-bit igual à
      uiL. Tamanho igual (185597952 bytes) e fontes do caminho das teclas iguais
      (`exec.c` e `girotron_keysim.S` no estado original, `girotron_desktop.c`
      sem o guarda), mas o conteúdo difere em 84 273 355 bytes e o `Build ID` é
      outro (`20261201-c3465efd` na uiL, `20261201-935ec79d` na uiO). Causas
      identificadas, nenhuma delas no código do simulador:
      1. revisão do script: `Build-GiroTron-RAMRoot-Image.sh` foi alterado às
         20:03:48, depois da uiL (imagem às 19:16:46) — o log da uiL diz
         "keyboard simulation mode" e o de agora diz "larger read-ahead buffer";
      2. a raiz MFS é recriada em cada build e leva datas dos ficheiros: a
         recompressão dá 84620829 bytes (uiL) contra 84621119 bytes (uiO), o que
         reescreve todo o módulo `mod06_memory` e daí a maior parte dos bytes
         diferentes.
      Conclusão honesta: a uiO é um candidato novo, construído com o código
      pedido; **não** é uma prova de build reprodutível byte a byte.
- [ ] Teste no pendrive (HP EliteDesk 705 G1) continua a ser o que decide: o
      QEMU só prova que a interface abre emulada.

### Como gravar a imagem no pendrive

```sh
# 1. identificar o dispositivo do pendrive (ex.: /dev/sdX; NAO usar uma particao)
lsblk -o NAME,SIZE,MODEL,TRAN

# 2. gravar (destroi o conteudo do pendrive)
sudo dd if=girotron-15b-uiO-key1-20261201.img of=/dev/sdX bs=4M conv=fsync status=progress

# 3. conferir a gravacao
sudo cmp -n 185597952 girotron-15b-uiO-key1-20261201.img /dev/sdX && echo IGUAL
```

No arranque do HP: escolher a entrada 1 (`GiroTron (VBE; HDC USB auto 0xDA)`) e
esperar o desktop.

## 2026-12-01 21:05:00 -03:00 (Windows) — uiN: teclas simuladas temporizadas (**REVERTIDA**: ver entrada de 22:10)

Pedido: construir outra imagem **a rigor** da `girotron-15b-uiL-key1-20261201.img`,
mexendo **só** no `GIROTRON_KEY_SIM_MODE`, para gerar teclas após atraso de 5 s
com pausa (não bloqueante) de 1 s entre cada simulação, e proteger a interface
do GiroTron dessas teclas.

- [x] Mesmo processo de construção da uiL: mesma referência
      (`girotron-15b-restauracao-base-20261118.img`), mesma comprimissão da
      root, `GIROTRON_KEY_SIM_MODE=1`. O log confirma 4 ocorrências de
      `-DGIROTRON_KEY_SIM_MODE=1` na compilação do carregador.
- [x] `sys/arch/i386/stand/lib/exec.c`: modo 1 passou a **5 s de atraso** e
      depois 3 injeções de ENTER, **1 s entre cada**. As esperas usam
      `wait_sec()` → `wait()`, que conta ticks de port 61h e tem **tecto**:
      nunca bloqueiam o arranque indefinidamente.
- [x] `girotron_keysim.S` sem alterações de comportamento: continua a injetar
      ENTER por `INT 16h AH=05h` (variante 1).
- [x] `girotron_desktop.c`: o desktop protege a interface das teclas
      simuladas — durante `KEY_SIM_GUARD_SECONDS` (8 s) a contar da abertura
      da entrada, o ENTER é ignorado e o facto é registado uma vez no
      `girotron-boot.log` (`handle_key()` + `key_sim_guard_until`).
- [x] Compilações: boot monitor e desktop `-Werror` passaram
      (`_tools/test-results/uiN-boot.log`, `uiN-desktop.log`).
- [x] Imagem: `_tools/downloads/girotron-15b-uiN-key5s-20261201.img`,
      SHA-256 `a140b16b2c179f72c4d3868eefa0a4411a34a7b9f46fed336fa8e8ea720e0851`,
      185597952 bytes, menu `default=1`, `timeout=60`.
- [x] QEMU visível curto: a interface arrancou e a janela inicial
      “BEM-VINDO AO GIROTRON” manteve-se — o ENTER simulado não mexeu na
      interface (`uiN-visible.final.png`, `uiN-visible.t060.png`).
- [x] `girotron-15b-uiL-key1-20261201.img` **não foi alterada**
      (SHA-256 `4885AD081C6537BD75734A7711B4BB73621A7E405FC262F4FB973E29954678B3`).
- [ ] Validação no HP EliteDesk 705 G1 continua necessária: o QEMU não prova
      a interação com o firmware real nem o efeito no arranque físico.

## 2026-12-01 20:41:00 -03:00 (Windows) — estado de arte do Eolita extraído da imagem

Pedido: abrir a imagem `girotron-15b-uiL-key1-20261201.img`, copiar exatamente
os moldes do Eolita que fazem FAT32/NTFS funcionar e documentar.

- [x] RAM-root extraída da imagem (`Extract-GiroTron-RamRoot.py`): 335544320 bytes.
- [x] Binário do Eolita retirado da RAM-root por carving de ELF
      (`Carve-GiroTron-Eolita.py`): 429132 bytes, SHA-256
      `8c169509a7b50cf2f904530e264ff31859f2acc36afbb1f50d3405917ea15421`.
- [x] Comparação de strings imagem↔build: “só na imagem” está **vazia**; a
      imagem não tem nenhuma mensagem que o código atual não tenha. As únicas
      strings extra do build são metadados do compilador (removidos pelo
      `strip -x` da imagem).
- [x] Provas de datas: `girotron_desktop.c` às 19:13:05 e imagem às 19:16:46 —
      a imagem foi construída depois da última alteração e não houve alteração
      posterior, logo **o código no projeto é o da imagem**.
- [x] Documentados os moldes exatos em **`EOLITA-FAT-NTFS.md`**:
      catálogo de fontes (`EOLITE_SOURCES_MAX 24`), escolha FAT→NTFS em
      `eolite_open_source()`, navegação por backend em `eolite_goto()`, fecho
      FAT/NTFS em `eolite_close_volume()`, ordem de fecho de transação em
      `eolite_flush_volume()`, garantias da biblioteca FAT (`io_error`,
      propagação de `dirent_update()`, fronteira `0x00`/0xE5) e verificação no
      dispositivo (`/var/run/girotron-fat-verify.log`).
- [x] Documentadas as 9 causas históricas dos problemas no Windows 10
      (secção 3 do mesmo ficheiro) e o procedimento de recuperação.
- [x] Ferramentas reutilizáveis criadas: `_tools/Carve-GiroTron-Eolita.py`,
      `_tools/Compare-GiroTron-Eolita.py`, `_tools/Show-GiroTron-Eolita-Diff.py`.
- [x] Nenhuma imagem nova foi criada e a `girotron-15b-uiL-key1-20261201.img`
      não foi alterada.

## 2026-12-01 19:17:05 -03:00 (Windows) — helper de teclas, montagem Eolita e uiL

- [x] Helper `girotron_key_sim` concluído em assembly (`sys/arch/i386/stand/lib/girotron_keysim.S`), integrado no `Makefile` da biblioteca e chamado em `exec.c` depois da carga dos módulos e antes de `vbe_commit`.
- [x] Três variantes disponíveis por `GIROTRON_KEY_SIM_MODE`: `1` injeta ENTER no buffer BIOS via INT 16h AH=05h; `2` drena no máximo 8 teclas pendentes; `3` consome no máximo uma tecla já disponível. Todas são finitas e não esperam indefinidamente. A imagem uiL usa modo 1; não são executadas as três em sequência.
- [x] Corrigida uma falha Eolita adicional: `eolite_goto()` usava `gfat_lookup()` mesmo quando o volume montado era NTFS; agora escolhe `gntfs_dir_find()` para NTFS e FAT apenas para FAT.
- [x] Aumentado `EOLITE_SOURCES_MAX` de 8 para 24; a lista já não perde fontes USB/partições depois de RAM + quatro partições SATA.
- [x] Desktop compilado `BUILD_DESKTOP_EXIT=0`; boot monitor com o helper `BUILD_BOOT_EXIT=0`; FAT boundary/metadata tests passaram.
- [x] uiL construída: `_tools/downloads/girotron-15b-uiL-key1-20261201.img`, SHA-256 `4885ad081c6537bd75734a7711b4bb73621a7e405fc262f4fb973e29954678b3`, 185597952 bytes, menu default=1/timeout=60.
- [x] QEMU visível curto concluído com capturas `uiL-visible.t030.ppm` e `uiL-visible.t060.ppm`; confirma apenas que a interface abre emulada, não boot/USB no HP.
- [ ] A causa física do ecrã preto e a escolha da variante de tecla correta continuam a exigir teste no HP. O helper está colocado na fronteira BIOS/VBE, mas a injeção BIOS não prova que o firmware específico aceite o evento.


## 2026-12-01 18:07:50 -03:00 (Windows) — uiJ reprovada / pedido de reversão

O operador reportou que a uiJ voltou a estragar o boot automático e a montagem de discos. Registo do fracasso: a alteração uiJ que continuava a sondar EHCI depois de xHCI e a alteração que removia a segunda espera do boot monitor foram revertidas no código para a política anterior à uiJ. A correção independente do Eolita (`eolite_close_volume`: NTFS não chama `gfat_sync`/`gfat_unmount`) foi mantida, por ser uma correção concreta de backend.

Pedido de uma imagem sem VBE mas com “driver VESA Radeon”. Investigação: VESA/VBE é o próprio framebuffer linear fornecido pelo BIOS; a documentação DRM/KMS upstream descreve uma API Linux e exige driver PCI/GPU, memória, modos, DMA/IRQ e firmware. A árvore MINIX deste projeto só tem `fb`/handoff VBE e não contém driver Radeon nativo. Não foi criado código externo incompatível nem uma imagem fictícia. O backend atual foi apenas documentado como VESA genérico; remover `/dev/fb0` deixaria o desktop sem saída.

### Variantes pedidas
- [ ] Imagem “sem VBE + Radeon VESA nativo”: **não construída**, por não existir implementação/ABI MINIX compatível nem base verificável; criar uma imagem sem saída gráfica seria enganador.
- [ ] Imagem revertida anterior: em construção como `uiK-revert-20261201`, preservando uiF/uiG/uiH/uiI/uiJ.

## 2026-12-01 17:44:23 -03:00 (Windows) — análise da sonda xHCI e uiJ

- [x] Causa USB comprovada nesta sonda: o arranque foi feito com `girotron_usb_controller=xhci`, não com `auto`. O inventário mostra dois xHCI e dois EHCI AMD FCH; o xHCI escolhido vê apenas a porta 3 com `ccs=1`, treina `speed ID 2` (low/full-speed) e regista `low/full-speed port left to the BIOS`. Não vê nenhum pendrive high-speed; por isso `urb submits=0`, `devmand` fica no ciclo de eventos sem `ADD`, e não existem `/dev/usb_disk*`. Esta amostra não prova uma falha do devmand.
- [x] Alterado o modo auto para continuar a sondar EHCI depois de xHCI, permitindo o caminho USB 2.0 do pendrive sem depender do xHCI que ficou com HID/BIOS. O modo forçado xHCI continua deliberadamente isolado e não deve ser usado para validar o pendrive na porta USB 2.0 preta.
- [x] Alterado o boot monitor para não executar uma segunda espera `awaitkey()` depois de `doboottypemenu()` ter escolhido a entrada. Isto remove uma fonte concreta de dependência da tecla no caminho entre menu, VBE e carregamento do kernel; a causa completa do ecrã preto só fica fechada no HP.
- [x] USBD recompilado: `BUILD_USBD_EXIT=0`; boot monitor recompilado: `BUILD_BOOT_EXIT=0`.
- [x] uiJ construída: `_tools/downloads/girotron-15b-uiJ-20261201.img`, SHA-256 `4092330b0c117c43eabd7b65134a628c8839f75f0a9ffb4cc8648814bdeb30b6`; menu confirmado pela ferramenta de patch como `default=1`, `timeout=60`. uiI/uiH/uiG/uiF preservadas.
- [ ] A sonda fornecida não contém uma execução do comando `rede`; não há `/var/run/girotron-net.status` nem `girotron-net.log` nela. Não é possível provar a etapa do desaparecimento Ethernet sem esse registo.
- [ ] A sonda fornecida não contém uma gravação FAT pelo Eolita. O código agora propaga falhas de diretório/flush e os testes host passaram, mas a compatibilidade Windows no dispositivo físico exige uma nova gravação e `fsck`/mtools ou verificação no Windows.


## 2026-12-01 15:54:53 -03:00 (Windows) — uiG reprovada pelo operador no HP

Pedido: continuar focado em todos os erros críticos. Relato: ecrã preto até teclar, automático USB/entrada falham, ativação DHCP congela, gravações FAT32 pelo Eolita só ficam visíveis no Windows após scandisk. Estes quatro problemas continuam ABERTOS; testes host e captura QEMU não os resolveram.

Nova evidência fornecida: devmand pid=60 VIVO, configurações lidas e ciclo de eventos alcançado. Nesta amostra específica girotron_usb_controller=uhci; inventário tem xHCI 1022:7814, OHCI 1022:7807/7809 e EHCI 1022:7808, nenhum UHCI. usbd falha HCD e RS tenta restart não implementado. O rc confirma erradamente startup contando menções usb_disk nos scripts de limpeza. O relato do modo auto é independente e não é explicado pelo UHCI forçado. Não há registo pós-ativação DHCP nos anexos, portanto não atribuir causalidade ao DHCP sem identificar a etapa.

### PENDENTES críticos desta ronda
- [ ] Corrigir falso positivo de prontidão USB; distinguir lançamento, HCD, servidor e enumeração.
- [ ] Diagnosticar seleção auto e vários controladores PCI; preservar entradas forçadas de diagnóstico.
- [ ] Identificar bloqueio antes/depois da entrega VBE, sem depender de tocar em teclas; não afirmar causa apenas pelo primeiro frame registado.
- [ ] Escolher placa de rede pelo inventário, não por sucesso de service up: e1000 anuncia-se antes de procurar hardware (source sef_cb_init_fresh). Aplicar limites e marcos reais.
- [ ] Reproduzir falha FAT com injeção de erros e múltiplos descritores/volumes; propagar falhas de metadados/flush; eliminar garantias falsas sobre scandisk Windows.
- [ ] Nova imagem só após compilar e verificar alterações; hardware continua requisito para encerrar os defeitos.

## 2026-12-01 15:22:24 -03:00 (Windows) — uiG construída e interface observada

- [x] Build integrado: BUILD_UIG_EXIT=0 em _tools/test-results/uiG-build.log. Compilação explícita de girotron_desktop.c, devmand/main.c e ehci.c. Root comprimida: 84615389 bytes.
- [x] Imagem final: _tools/downloads/girotron-15b-uiG-20261201.img; 185597952 bytes; SHA-256 b6f0030121467d4cfeb139a78b404bae6f9f344362ae374d82704b5d94ee0385; menu default=1, timeout=60; Build ID 20261201-1d164a2e. ui27/uiF e imagem intermédia preservadas.
- [x] 12 testes Python de supervisor/guardas/contratos passaram; contratos de fonte não substituem testes funcionais de arrastar/largar.
- [x] FAT: FAT32_TESTES_OK (inclui FAT12/16/32 e fsck/mtools), em uiG-fat-tests.log.
- [x] NTFS: NTFS_ESCRITA_OK (14 imagens), NTFS_TEST_EXIT=0, em uiG-ntfs-tests.log. Apenas cópias temporárias do banco usadas.
- [x] QEMU visível: última tentativa SDL gl=off com QMP e 180 s completou; capturas uiG-visible-final.*.png. Primeiras duas tentativas falharam na ligação/negociação QMP; não foram tomadas como resultados do guest. Captura final mostra desktop/terminal; captura t090 mostra modal de dispositivos. O operador também apresentou essas capturas.
- [x] Diagnóstico no QEMU: devmand pid=60 vivo=sim, log não vazio e parsing/limpeza/entrada no loop visíveis. O painel ainda mostra ausência de HCD/URBs/disco nessa amostra; não há prova de funcionamento USB.
- [ ] Validação de arranque, EHCI e DHCP no HP EliteDesk 705 G1. Nenhum sucesso do QEMU dá esta tarefa por resolvida.
- [ ] Drivers nativos Radeon R7/áudio HDA não implementados. Mantido VBE e suporte de áudio existente; não foi anunciado suporte nativo inexistente.
- [ ] Arrastar/largar implementado como cópia para a pasta atual da janela destino, sem sobrepor nomes; não inclui largar sobre subpastas, desktop persistente nem mover pastas FAT/NTFS na mesma unidade. Limite de 64 entradas por pasta agora produz erro, não cópia silenciosamente truncada.
- [ ] Integração pkgin informa falta do binário nesta imagem; não inclui bootstrap/repositório nem garante instalação de pacotes. format/scandisk existentes preservados; não foi implementado chkdsk NTFS completo.

Imagem é candidata de teste, não entrega de todos os pedidos concluídos. Indicadores amarelos USB/NET significam pedido/lançamento e não saúde, link ou Internet. A rodada QEMU usou CD emulado e entrada PS/2: não exercitou equivalência com pendrive/portas do HP. Próximo teste no HP: mesmo menu EHCI/porta preta da uiF, recolher boot.log, sonda completa e devmand-debug.log/girotron-devmand.status; depois, separadamente, ativar DHCP e recolher girotron-net.log/status.

## 2026-12-01 15:07:15 -03:00 (Windows) — Pedido de ronda integrada e imagem

O operador pede implementar o máximo de correções e funcionalidades numa ronda, construir uma imagem e fazer apenas um teste QEMU visível para confirmar que a interface aparece; validação de boot/USB só no HP real. Preservar artefactos anteriores. Não substituir drivers nativos em falta por afirmações de suporte.

### Checklist da ronda integrada
- [x] Encontrada incompatibilidade objetiva: inet_config.c constrói ec_label como driver_instância; netinit lançava sem -label. Passa a lançar com rótulo driver_0 e instance=0.
- [x] Adiado INET/lwIP do rc base e daemons rc.net para ativação manual; removido service down inet do netinit. Comandos de rede com limites de espera e captura de saída.
- [x] EHCI: reconhecer mudanças PORTSC preservando PE/PO/PR; antes o acknowledge escrevia PE=0, desativando a porta. Reset afirma PR sem PE e desativa PR explicitamente depois da espera.
- [x] devmand: yyrestart entre ficheiros e validação dos caminhos/eventos; supervisor e diagnóstico em ficheiro preservados.
- [x] Desktop: arrastar/largar copia para a pasta atual de outra janela Eolita num filho; indicador COPIAR +; não remove a origem nem sobrescreve destinos. Pastas na mesma unidade FAT/NTFS recusadas sem resolução segura de ancestrais; não é um desktop completo.
- [x] Cópia: rejeitar mais de 64 entradas por pasta em vez de truncar silenciosamente; tratar ficheiros vazios, escritas curtas e tamanho inesperado; impedir cópia de pasta MINIX para dentro de si mesma.
- [x] Indicadores K/M/USB/NET junto à resolução; presença/lançamento não são prova de dispositivo operacional. Vídeo continua identificado como VBE.
- [x] pkgin reconhecido pelo console gráfico: executa binário MINIX existente sem shell intermediário ou reporta ausência; não instala um binário fictício. Não há pkgin no destdir consultado.
- [ ] Compilação integrada, imagem nova e verificação curta QEMU visível.
- [ ] HCIs no HP, vídeo/som nativos, desktop completo e integridade de armazenamento no hardware continuam sem validação/conclusão.

## 2026-12-01 14:57:17 -03:00 (Windows) — Progresso parcial da retoma

- [x] Adicionado código-fonte do devmand ao projeto com diagnóstico imediato em ficheiro, stdout sem buffering, verificação de fopen do PID/configuração, rejeição de erros do parser e correção de uso de caminho já libertado. Não prova a causa do desaparecimento no HP.
- [x] Adicionado supervisor girotron-devmand-run: regista o PID filho e o resultado de wait, incluindo terminação por sinal. Integrado nos dois caminhos de lançamento e no staging RAM-root. A espera é pela vida do daemon, num processo em segundo plano; não é pré-condição do desktop.
- [x] Rede: exclusão mútua por mkdir, validação sintática de IPv4/configuração e estado SEM-IP em vez de ATIVO sem endereço; endereço configurado não é anunciado como Internet comprovada.
- [x] Desktop: não sobrescreve estado em cliques repetidos e regista erros de fork/exec. Ativação continua manual.
- [x] Compilação MINIX/i386 devmand: BUILD_DEVMAND_EXIT=0; log em _tools/test-results/devmand-safe-build.log (compilação main.c e link).
- [x] Compilação MINIX/i386 desktop: BUILD_DESKTOP_EXIT=0; log em _tools/test-results/desktop-safe-net-build.log (compilação girotron_desktop.c e link).
- [x] Oito testes host passaram: quatro do supervisor e quatro de guardas de rede, incluindo subcasos de configuração inválida. Scripts shell verificados com sh -n; ficheiros alterados normalizados para LF.
- [ ] INET: o ciclo down/up original permanece; não foi estabelecida a alternativa correta nem resolvido o congelamento. O rs.inet consultado reinicia serviços dependentes e escreve no console, mas não contém reboot direto.
- [ ] Ainda não foi construída imagem com estas alterações nem executado teste no HP. Não instalar resultados intermédios como correção validada.
- [ ] Os quatro HCIs, drag-and-drop, drivers nativos Radeon/som, ícones e melhorias NTFS/FAT/format/scandisk/pkgin continuam pendentes. Nenhum destes foi dado por concluído nesta ronda.

Limitações: lock de rede deixado por SIGKILL permanece até reiniciar; validação atual de IPv4 não valida contiguidade da máscara nem conectividade; comandos de serviço do netinit ainda precisam de supervisão com timeout; os scripts de limpeza do devmand ainda usam system e os novos marcos permitem identificar se param nessa etapa. Preservadas as imagens existentes, VBE e controlos manuais.

> **Nota sobre datas/horas:** todas as datas e horas neste ficheiro são as do
> **Windows** (máquina do operador). As datas/horas das **sondas** do MINIX
> **não são consideradas** porque o relógio da BIOS dentro do MINIX está a
> divergir do relógio do Windows. Usar sempre o relógio do Windows como
> referência.

---

## REGRAS DE TRABALHO (permanentes)

1. **Não contrariar as ordens do operador nas implementações.** As ordens dadas
   pelo operador são para cumprir como estão.
   - Se, ao implementar, houver **divergência** (ex.: uma ordem parece arriscada,
     ambígua, ou entra em conflito com outra), **não decidir sozinho**: abrir um
     **menu de questionário** com opções para o operador escolher o que fazer, e
     esperar a decisão.
   - Só se avança sem perguntar quando a ordem é clara e não há conflito.

2. **Todos os pedidos de implementação ficam registados neste ficheiro**, com
   **data e hora (Windows)**.

3. Os pedidos **ainda não implementados** ficam num **bloco separado** (secção
   "PENDENTES") com **checklist** (`- [ ]` / `- [x]`). À medida que forem sendo
   implementados, marcam-se no checklist.

4. **Datas/horas das sondas do MINIX são ignoradas** (relógio da BIOS divergente
   do Windows) — ver nota no topo.

5. **NUNCA CONFIAR NO QEMU PARA CORREÇÕES DE INICIALIZAÇÃO.** (registado
   2026-12-01 08:32) O erro de inicialização — a interface não arrancar /
   "só arranca quando teclo" — **só é evidenciado (visto) na MÁQUINA REAL**,
   **nunca no QEMU**. Uma correção de arranque/inicialização que "passa" no
   QEMU **não prova nada**: validar SEMPRE em hardware real. O QEMU pode
   confirmar coisas que não têm a ver com o arranque (ex.: arrancar sem reset),
   mas **não** serve para dar por corrigido um problema de inicialização.

---

## PEDIDOS REGISTADOS

### 2026-12-01 00:04 — Regras de trabalho
- Não contrariar ordens; divergência → menu de questionário.
- Registar todos os pedidos aqui com data/hora (Windows).
- Pendentes em bloco separado com checklist.
- Ignorar data/hora das sondas (BIOS MINIX divergente do Windows).

### 2026-11-30 (sessão de correção do arranque)
Pedidos que vieram da tua análise das sondas e da conversa:

1. **Corrigir a imagem 15b (UI16) para arrancar até um desktop usável.**
2. **"Ainda tem que teclar para aparecer a interface do Girotron."**
3. **"Está sem mouse funcional."**
4. **Interface de internet**: falta acabar para (a) funcionar o comando `ping` e
   (b) mostrar a interface de conexão no **modal de drives e dispositivos**.
5. **"O format não consegue formatar FAT32."**

### 2026-12-01 00:04 — Manter a ui27 com net_enable
- Manter a imagem **`girotron-15b-ui27-20261130.img`**.
- **Quero o `net_enable`** — foi provado que **não houve reset**; não apagar.

### 2026-12-01 08:32 — Reverter as correções de arranque da interface
- **Reverter as modificações anteriores de correção para iniciar a interface**:
  - **(A)** `minix/releasetools/girotron_x86.rc` — `launch_desktop()`, o selftest
    do `minixai` em segundo plano.
  - **(B)** `minix/commands/girotron/girotron_desktop.c` — "ORDEM DE ARRANQUE
    (2026-11-29): primeiro o frame, depois a entrada" (o "segundo flush de
    framebuffer" antes de abrir a entrada).
- **Estado:** à espera de decisão do operador (pedi para mostrar os excertos
  exatos de A e B antes de editar). Ver regra 5 (não confiar no QEMU).

---

## FEITOS (implementados)

- [x] **Arranque até ao desktop (pedido 1).** Causa: o `minixai selftest`
      bloqueava ~60 s a função `launch_desktop` no `rc`. Passou a correr em
      **segundo plano** (`( ... ) &`) em `minix/releasetools/girotron_x86.rc`.
      A sonda ui26 confirma: `primeiro frame escrito` e o selftest só correu
      depois. (2026-12-01 00:04)
- [x] **`net_enable` na ui27 (pedido "manter ui27 com net_enable").** O build
      `Build-GiroTron-RAMRoot-Image.sh` volta a criar `/etc/girotron-net-enable`
      (0444, no mtree). Imagem `girotron-15b-ui27-20261130.img` reconstruída
      (SHA-256 `fa1a2361eae481b9a8f2691ce28030d49e475061875042d07ea3ab12371f38aa`).
      QEMU: 1× `rc.local started`, sem panic/reboot. (2026-12-01 00:04)
- [x] **Binário `girotron` reconstruído na imagem.** Build passa a compilar
      `minix/commands/girotron` e a copiar para o RAM-root (strings `REDE:` /
      `INTERNET:` presentes no binário). (2026-12-01 00:04)
- [x] **Modal de drivers mostra estado de rede (parte do pedido 4b).** Novas
      linhas `REDE: ...` e `INTERNET: ligada/desligada` no modal (CTRL+ALT+U),
      lidas de `/var/run/girotron-net.status`; `DRIVERS_MODAL_LINES` 17→20.
      (2026-12-01 00:04)

---

## PENDENTES (ainda não implementados)

- [~] **P0 — Reverter as correções de arranque da interface (A/B) para teste.**
      Pedido em 2026-12-01 08:32. **Duas imagens de teste construídas**
      (2026-12-01 08:52), cada uma com uma reverção separada, para testar na
      **máquina real** e decidir qual correção estava certa/errada:
      - **`girotron-15b-uiA-20261201.img`** = reverte **só A** (`rc`:
        `launch_desktop` → `minixai` selftest em **primeiro plano**, bloqueia o
        desktop). SHA-256 `964bc519e9215b1789c2f49675e40a00c11831d2d5e174a5ecf419c1cde6893f`.
      - **`girotron-15b-uiB-20261201.img`** = reverte **só B** (desktop:
        abre a entrada **antes** do 1.º frame; **sem o "segundo flush"**).
        SHA-256 `69c4e65727bf75a60a0cd9ccdff8248d28497c217f6c131a337e0a036a375ce4`.
      - **Código-fonte restaurado** ao estado corrigido (A em segundo plano + B
        frame-antes-da-entrada). **Falta:** teste em hardware real (QEMU não vale
        — regra 5).

      **Correção do relato pelo operador (2026-12-04):** a pane/tela escura já
      está congelada antes do primeiro frame e a interface nunca aparece. O
      operador nunca atribuiu à tecla a causa da pane ou de eventual reinício;
      não tratar as tentativas de teclar durante a tela escura como gatilho.
      As hipóteses de saturação de CPU, rede e firmware/driver permanecem sem
      confirmação e não estabelecem causalidade com a tecla.

- [ ] **P2 — "Ainda tem que teclar para aparecer a interface" (pedido 2).**
      Mitigado (o primeiro frame já sai antes de abrir a entrada), mas **não
      confirmado** em hardware real. Próximo passo possível: forçar um *reflush*
      do framebuffer logo após abrir a entrada; validar na máquina física.

- [ ] **P3 — Mouse não funcional (pedido 3).**
      A sonda mostra o rato USB a ficar com o BIOS (emulação PS/2) e
      `eventos=0` (USB HID=0, PS/2=0). Precisa de iteração no `pckbd` / `usb_hid`
      com acesso ao hardware real.

- [ ] **P4a — `ping` a funcionar (pedido 4a).**
      `net_enable` ativado na ui27 → o `net_bootstrap`/`netinit` passa a correr
      (driver → inet/lwIP → DHCP). **Falta confirmar em hardware** que o `ping`
      do Eolita responde e que a rede sobe sem reset.

- [ ] **P4b — Interface de conexão no modal (pedido 4b).**
      Linhas `REDE:`/`INTERNET:` já aparecem (feito). **Falta**: mostrar o IP
      obtido por DHCP e o estado do `ai_netd`, e confirmar no hardware.

- [ ] **P5 — `format` FAT32 (pedido 5).**
      Passa no teste host (`Test-Girotron-Fat32.sh` → `FAT32_TESTES_OK`), mas
      **falha em hardware real**. Falta a mensagem de erro exata do Eolita para
      diagnosticar (dispositivo certo? montado? permissões?).

---

## HISTÓRICO DE ALTERAÇÕES DE CÓDIGO (referência)

- `minix/releasetools/girotron_x86.rc` — `minixai selftest` em segundo plano
  (não bloqueia `launch_desktop`). Debug removido.
- `Build-GiroTron-RAMRoot-Image.sh` — compila o comando `girotron` e copia-o
  para o RAM-root; cria `/etc/girotron-net-enable` (0444) + mtree.
- `minix/commands/girotron/girotron_desktop.c` — modal de drivers com
  `REDE:`/`INTERNET:`; `DRIVERS_MODAL_LINES` 20. (Debug removido.)
- `minix/commands/girotron/girotron.c` — sem alterações funcionais (debug
  removido).
- `_tools/Build-GiroTron-15b-UsbDrivers-Image.sh` — sincroniza
  `girotron.c` / `girotron_ipc_client.c` para a árvore MINIX antes do build.

---

## PEDIDOS DE 2026-12-01 09:51 (nova direção após testar uiA/uiB)

**Contexto:** o operador testou **uiA** e **uiB** — **nenhuma mostrou a
interface**. Na **uiB** o ecrã congelou ANTES da interface, deixando visível o
painel de arranque (transcrito em `x:/novo 11.txt`): chega a
`4/4 a pintar o primeiro frame da interface`, `minixai role=master porta=0000`,
`framebuffer 1024x768 bpp=32 linha=4096 bytes=3145728`, `entrada completa
/dev/kbdmux e /dev/mousemux abertos` — e depois **congela**.

1. **INET só manual** — deixar de auto-ativar o inet no arranque
   (`net_bootstrap`/`netinit`). Ativação passa a: (a) um **comando no console**
   e (b) um **botão próprio** na interface.
2. **VBE/VESA — driver TRANSPARENTE (FOCO).** O erro está no driver de vídeo:
   um **logo injetado dentro do driver de vídeo** esconde os logs de
   carregamento. Construir/forçar um driver transparente (à mão) para os logs
   ficarem visíveis.

### Diagnóstico (fb / logo)
- O logo está em **`minix/drivers/video/fb/fb.c`**: `fb_open()` chama
  `paint_bootlogo()` / `paint_restartlogo()` → `paint_centered()` (usa
  `logos.h`) — pinta o logo assim que o `/dev/fb0` abre.
- Já existia `minix-3.3.0-girotron-hide-fb-bootlogo.patch`, mas **nunca era
  aplicado** (sem caso em `patch_marker_present`) e só removia a chamada ao
  `paint_bootlogo` (deixava `paint_restartlogo`).

### FEITO 2026-12-01 09:51 — fb transparente (imagem uiC)
- `minix/drivers/video/fb/fb.c` (cópia no projeto): `static const int
  girotron_fb_transparent = 1;` + guardas em `paint_bootlogo` e
  `paint_restartlogo` → **não pinta logo** (pass-through). `keep_displaying_restarted`
  **não** foi tocado (para não quebrar o contexto do patch `vbe-handoff`).
- `_tools/Build-GiroTron-15b-UsbDrivers-Image.sh`: passa a `sync_minix_file
  minix/drivers/video/fb/fb.c` (força o fb.c do projeto na árvore MINIX).
- `minix/patches/apply-girotron-minix-patches.sh`: retirado o
  `apply_patch_file ...hide-fb-bootlogo.patch` (substituído pela sincronização).
- **Imagem de teste:** `_tools/downloads/girotron-15b-uiC-20261201.img`
  (SHA-256 `5babfd51970509d165df32f8fce5766575407f8fdf35b4d885f5774ff2779e35`).
  `fb.c` compilou com `-Werror` (sem avisos). Testar na **máquina real**
  (QEMU não vale — regra 5).

### PENDENTE 2026-12-01 09:51 — INET manual (console + botão)
- [x] Tirar o auto-arranque do inet (`net_bootstrap`/`netinit`) do caminho de
      arranque. (2026-12-01 10:27 — `net_bootstrap()` renomeado para
      `net_activate()` e a chamada no `main()` foi removida.)
- [x] Adicionar **comando de console** para ativar o inet. (2026-12-01 10:27 —
      comandos `inet`/`rede` → `CONSOLE_TOOL_INET` → `tool_inet()` →
      `net_activate()`.)
- [x] Adicionar **botão** na interface para ativar o inet. (2026-12-01 10:27 —
      botão **"ATIVAR INET"** no modal de Drives e dispositivos (CTRL+ALT+U),
      `DRIVERS_MODAL_ACTIONS` 3→4; ação 2 → `net_activate()`.)
- Várias edições em `minix/commands/girotron/girotron_desktop.c`. Ficheiro
  normalizado para LF. Build `-Werror` OK → **imagem de teste
  `girotron-15b-uiD-20261201.img`** (SHA-256
  `bf38983f2db78459df4c6beed90dc667302c3627a0d1b8ff7452c14042eb422a`). Inclui
  também o fb transparente da uiC (sem logo). Testar na **máquina real**
  (QEMU não vale — regra 5).
### PENDENTE 2026-12-01 11:29 — 3 correções (format, ping/rede, tecla Windows)
- [x] **`format` não obtinha o tamanho do disco.** Causa: usava
      `lseek(fd,0,SEEK_END)`, que num dispositivo de bloco do MINIX devolve 0.
      Corrigido com `minix_sizeup(device, &u64)` (usa `ioctl(DIOCGETP,
      struct part_geom)`) com recurso a `lseek` só como último recurso. O
      tamanho passou de `off_t` (32 bits, rebentava >2 GiB) para
      `unsigned long long`. Incluído `<minix/partition.h>`.
- [x] **`ping 8.8.8.8` dizia "sem resposta" com `ip=desconhecido`.** Duas
      causas: (1) sem porta indicada o `ping` ligava à **porta 0**
      (`connect()` inválido) — passa a usar 80 (HTTP); (2) o `sed` do
      `girotron-netinit.sh` procurava `"inet <ip>"`, mas o `ifconfig` do MINIX
      escreve `"address <ip>"` — nunca casava, logo o estado ficava sempre em
      `ip=desconhecido`. Agora lê `address` e espera até ~15 s pelo DHCP.
- [x] **Tecla Windows (GUI) → foco no dock + submenu + TAB.** `handle_key()`
      passou a tratar `INPUT_KEY_LEFT_GUI`/`RIGHT_GUI` (0xE3/0xE7, entregues
      pelo pckbd 0x5B/0x5C e pelo usb_hid usage 0xE3) como **captura global**:
      põe `active_window=-1`, `dock_focus_letter(0)` (abre logo o submenu da 1ª
      letra). Com o submenu aberto, **TAB** percorre os botões (letras),
      reabrindo o submenu de cada uma. As modais (MSX/drivers/reinício) têm
      prioridade.
- Edições em `minix/commands/girotron/girotron_desktop.c` e
  `minix/releasetools/girotron-netinit.sh` (LF). Build `-Werror` OK → **imagem
  de teste `girotron-15b-uiE-20261201.img`** (SHA-256
  `c0ff4b7de0aa0d303fabca98be3ae0f125e7b71aa12d3bae6d513d630fe11294`). Inclui
  também o fb transparente (uiC) e o inet manual (uiD). Testar na **máquina
### 2026-12-01 12:21 — Internet: modal de configuração + IP estático (uiF)
Erros dos anexos: `ai_netd: socket: Device not configured (6)` (sem IP/rota) e o
DHCP a não entregar endereço (`ip=desconhecido`). O `kill: 58: No such process`
em `rc-errors.log` é só o `kill -0` a detetar que o **devmand** morreu (cosmético).
- `girotron-netinit.sh`: lê `/var/run/girotron-netcfg`; em modo `estatico` faz
  `ifconfig -h <ip> -n <mascara>` + `add_route -g <gw>`; em `dhcp` mantém o
  dhcpd (parse `address`, espera ~15 s). O `ai_netd` **só arranca com IP**
  (evita o `socket ENXIO`).
- `girotron_desktop.c`: **modal CONFIGURAR INTERNET** (CTRL+ALT+N e botão
  "REDE" no modal de drivers CTRL+ALT+U). Campos: Modo (DHCP/ESTÁTICO), IP,
  Máscara, Gateway; TAB muda de campo, ENTER aplica, ESC fecha. Grava
  `/var/run/girotron-netcfg` e chama `net_activate()`.
- **Boot:** o arranque completa (desktop, entrada, PCI/at_wini/ahci de pé). O
  pendrive USB não enumera porque o **devmand morre ao fim de ~30 s**
  (`devmand-debug.log` vazio) — driver/hardware a tratar em separado; o
  `kill: 58` é apenas diagnóstico.
- Build `-Werror` OK → **`girotron-15b-uiF-20261201.img`**
  (SHA-256 `0dcff428fcd98973ae23dde656a094894caea55839e3329a23d1dee9b1fa457f`).
  Testar na **máquina real** (QEMU não vale — regra 5).
  real** (QEMU não vale — regra 5).
## 2026-12-01 14:49:31 -03:00 — Retoma: HP EliteDesk 705 G1 / pedido de sistema completo

Pedido do operador: concluir xHCI/EHCI/OHCI/UHCI no HP EliteDesk 705 G1 (BIOS 2014, Radeon R7); corrigir Internet e desktop; arrastar/largar pastas e ficheiros; vídeo e som nativos; ícones de dispositivos junto à resolução; melhorar NTFS/FAT e integrar format, scandisk e pkgin na interface.

### PENDENTES — checklist desta retoma
- [ ] Diagnosticar e corrigir a saída do devmand antes do lançamento do usbd; capturar etapas e código de saída sem depender do terminal.
- [ ] Validar os quatro HCIs no equipamento real, incluindo enumeração, HID e leitura/escrita USB.
- [ ] Rede manual: impedir ativações concorrentes, verificar ciclo de vida INET, eliminar estado ATIVO sem IP e apresentar falhas reais.
- [ ] Desktop: arrastar/largar de pastas/ficheiros com semântica segura e testes.
- [ ] Inventário e ícones de dispositivos junto à resolução com estado real.
- [ ] Driver nativo de vídeo Radeon R7 e driver de som correspondente ao hardware identificado; não confundir VBE ou beep com suporte nativo.
- [ ] Melhorias NTFS/FAT e testes de integridade em imagens descartáveis.
- [ ] Integração dos comandos format, scandisk e pkgin com a interface, sem operações destrutivas implícitas.
- [ ] Construir imagem nova, preservar ui27/uiF e validar no HP; compilação/QEMU não provam correção de arranque.

Evidência relida: X:\girotron-boot.log mostra devmand pid=58 vivo=nao log_bytes=0; X:\sonda.txt confirma usbd.started/URBs/dispatcher ausentes. Estas observações não determinam se houve crash, sinal, bloqueio anterior ou outra causa. A sonda foi consultada pela sequência/estado, ignorando as suas datas. Corrigem-se as conclusões categóricas de entradas anteriores: log vazio não prova segfault; socket ENXIO não prova falta de DHCP; ausência de inet/IP e falha TCP a 8.8.8.8:80 não são diagnóstico suficiente de Internet. O código atual ainda publica ATIVO sem IP e reinicia INET incondicionalmente. A árvore de áudio consultada contém sb16/es1370/es1371, não prova suporte ao HP.
## 2026-12-01 16:19:12 -03:00 (Windows) — uiH construída após nova ronda crítica

- [x] Corrigido falso positivo USB: o rc deixa de usar menções usb_disk/scripts de limpeza do devmand; só /var/run/girotron-usbd.ready, publicado pelo usbd depois de HCD + devman + servidor USB + scheduler URB, conta como pronto.
- [x] Auto USB alterado para manter famílias xHCI/EHCI inicializadas em conjunto quando disponíveis, em vez de abandonar EHCI porque xHCI não viu dispositivos; controladores legacy continuam protegidos por girotron_usb_legacy, com companheiro OHCI tratado separadamente. Isto é uma hipótese orientada pelo inventário do HP, não validação física.
- [x] INET passa a escolher o driver por /proc/pci e IDs extraídos dos .conf dos drivers, evitando que o e1000 anuncie-se antes de procurar hardware. Foram adicionados 4 testes de seleção PCI.
- [x] FAT: falha de atualização do diretório deixa de devolver sucesso depois de dados escritos; erro I/O fica persistente e impede sync/mark_clean; corte só remove a origem depois da sincronização do destino; fronteiras de setores/LFN deixam de deixar entradas atrás de marcador de fim. FAT_DIRECTORY_BOUNDARIES_VISIBLE, FAT_METADATA_FAILURE_PROPAGATED e FAT32_TESTES_OK passaram.
- [x] Boot/VBE (registro histórico posteriormente corrigido): `vbe_activation_beep()` e a espera de polling do boot monitor deixaram de depender de INT 15h/86h/tick BIOS; a função e sua chamada foram removidas em uma alteração posterior. O beep não é mantido; o handoff VBE é verificado na candidata atual.
- [x] Bootloader VBE: `vesa on` procura primeiro o modo EDID em 32 bpp e depois RGB565/16 bpp; sem EDID/modo compatível procura 640x480x32/16 e mantém o modo corrente se não houver LFB utilizável. `vesa WxH` sem bpp passa a preferir 32 bpp, e falha de `vbe_commit()` não espera mais cinco segundos. O driver `/dev/fb0` já mapeia o LFB com `SYS_PRIV_ADD_MEM` + `vm_map_phys`; não é um driver Radeon acelerado.
- [x] Compilações: BUILD_DESKTOP_EXIT=0, BUILD_USBD_EXIT=0, BUILD_BOOT_MONITOR_EXIT=0. Testes de rede/supervisor/guardas/contratos passaram.
- [x] Imagem candidata: _tools/downloads/girotron-15b-uiH-20261201.img, SHA-256 d722578c7eabfc1bc4d157e58a66a5eb2b69baae414b7be84bff1fd337f5b182, menu default=1, 	imeout=60; rawroot SHA-256 d9ec3ee66d0f96c2ed38f6e43d1b2ba9e0a0e34b0d8d82d942183e39bb844de5. uiF/uiG preservadas.
- [ ] HP: ecrã preto sem tecla, input, auto USB/EHCI/OHCI, DHCP e escrita FAT no Windows continuam sem prova de resolução. Não declarar corrigidos até nova sonda no equipamento real.

A gravação FAT agora falha de forma explícita se o setor de dados foi escrito mas o diretório/flush não foi confirmado; isto evita falsa mensagem de sucesso, mas pode deixar dados órfãos num corte de energia — o teste de hardware deve verificar a unidade após fechar normalmente. Para o HP, testar primeiro uiH menu 1 automático, depois menu EHCI apenas se necessário, sempre numa variável por arranque; recolher girotron-boot.log, girotron-hdc.log, girotron-usbd.ready, devmand-debug.log e uma nova sonda.
## 2026-12-01 16:50:12 -03:00 (Windows) — Regressão do Eolita corrigida / VESA genérico uiI

- [x] Corrigida a regressão crítica de montagem: eolite_close_volume() desmontava NTFS e depois chamava gfat_sync()/gfat_unmount() sobre o objeto FAT errado. Agora só sincroniza/desmonta FAT quando o backend é FAT; NTFS só desmonta NTFS.
- [x] O framebuffer não foi removido: não existe outro driver de vídeo no projeto que substitua /dev/fb0. O caminho foi renomeado/documentado como VESA genérico, mantendo o handoff linear VESA e removendo logos/bloqueios de escrita. b compilou com BUILD_VESA_FB_EXIT=0.
- [x] Desktop/FAT compilou com BUILD_DESKTOP_EXIT=0; FAT_DIRECTORY_BOUNDARIES_VISIBLE e FAT_METADATA_FAILURE_PROPAGATED passaram.
- [x] uiI rawroot construída com BUILD_UII_RAWROOT_EXIT=0; imagem final _tools/downloads/girotron-15b-uiI-20261201.img, SHA-256 8de7d16e865421d7b27bf64a8544625579cb000779d87a927851456d3e3dac14, menu default=1 timeout=60. uiF/uiG/uiH preservadas.
- [ ] A eliminação definitiva do ecrã preto continua a exigir teste no HP. VESA genérico pode iniciar o desktop se o BIOS entregar um modo linear válido; não cria um driver Radeon nativo nem prova equivalência sem hardware.

## 2026-12-04 — VBE EDID v3 e verificação do arranque INET

- [x] Candidata v2 construída a partir da v4, com boot monitor VBE atualizado.
  A v3 preserva seus módulos e menu, mas altera o comando VBE da entrada
  padrão para `vesa on`: `girotron-15b-v13-vbe-edid-auto-smp4-avx-sysai-v3.img`,
  SHA-256 `19cace7a8f8214ed53d9c17e310aa947b2dca814eba2ff3f599cdb2b45a3c6483`.
- [x] QEMU Haswell/4 CPUs/xHCI selecionou 1280x800 pelo EDID e exibiu o desktop;
  primeiro frame reconhecido em 73 s. `SYS_AI_KERNEL_TEST: PASS` confirmou
  execução nos CPUs 1–3. O teste foi rodado numa cópia temporária com `vesa on`,
  cujo hash foi comparado com a imagem v3 e é idêntico.
- [ ] AVX continua com seis comparações corretas e filho com saída 0, mas o
  processo externo termina com status 240. Validação física no HP/SMM pendente.
- [x] Confirmado que `inet`/`lwip` não iniciam automaticamente: as entradas de
  serviço em `/usr/etc/rc` foram substituídas e `/etc/rc.net` está inerte;
  `net_activate()` é chamado por ações explícitas do usuário. No QEMU, NET
  permaneceu apagado. Ressalva: o construtor ainda inclui
  `/etc/girotron-net-enable`, que pode fazer o modal indicar “Internet ligada”
  antes do serviço estar ativo; verificar `/var/run/girotron-inet.started` ou
  o estado do `netinit`.

## 2026-12-04 — VBE v4: input tardio e limpeza visual

- [x] No boot VBE normal, `girotron_x86.rc` aguarda
  `/var/run/girotron.desktop.ready` antes de iniciar `input`/`pckbd`. O desktop
  publica o marcador após o primeiro `flush_framebuffer()`.
- [x] Removidos os painéis de carregamento que exibiam logs após o VBE. Depois
  de abrir `/dev/fb0`, o desktop limpa o framebuffer antes de desenhar a UI;
  os logs de diagnóstico em arquivo/serial continuam disponíveis.
- [x] Construída a candidata
  `girotron-15b-v13-vbe-edid-auto-input-late-smp4-avx-sysai-v4.img`, derivada
  da v3, SHA-256
  `a2c82a56df40bba0ac64a69437d56610823986c954bbce9918ba30ce78d75803`.
- [x] QEMU: primeiro frame em 68 s, resolução 1280x800; `input` iniciou após
  o marcador do primeiro frame. Foi tentada injeção pré-frame de tecla/mouse,
  mas não há confirmação de que o guest recebeu os eventos. O serial não
  registrou panic/reset nessa execução.
- [ ] `SYS_AI_KERNEL_TEST` não chegou a PASS nessa execução; o teste AVX
  terminou com status externo 240. A estabilidade e a recepção de input no HP
  EliteDesk continuam sem validação física.
- [x] Corrigido o relatório do executor QEMU: `i8042` agora reflete a opção
  `--ps2`/o argumento `-machine`; o resumo histórico da execução v4 dizia
  `i8042=off`, embora o comando gravado usasse `-machine pc`.

## 2026-12-04 — Sonda persistente PAE e bloqueio antes do VM

- [x] A sonda de framebuffer foi alterada para o VM enviar um status pequeno
  por `SYS_DIAGCTL`; o kernel valida que o chamador é o VM e desenha o painel
  diretamente no LFB. Os estados cobrem `VM INIT`, carga ELF, mapeamento/cópia
  da pilha, `exec` e `VM READY`, com errno, VSP, tamanho e região.
- [x] O patch reverso passou a seco contra a árvore MINIX modificada; o
  instalador de patches reconhece o novo marcador enum. VM e kernel SMP
  recompilaram sem erro, e a criação do módulo RAM-root terminou.
- [x] Candidata construída da imagem v13
  `girotron-15b-v13-vbe-edid-auto-input-late-smp4-avx-sysai-v4.img`
  (SHA-256 `a2c82a56df40bba0ac64a69437d56610823986c954bbce9918ba30ce78d75803`).
  `replace_girotron_ramroot.py` confirmou `BOOT.CFG preserved`. Imagem
  resultante: `girotron-15b-v13-vbe-edid-auto-input-late-smp4-avx-sysai-v4-pae-vbe-diagctl.img`,
  SHA-256 `5237e9f28fa9d689b766361e82597f57c5f8b6c6559e0274b7829e7017d8089b`.
- [x] Execução QEMU automatizada por 483 s com 2048 MiB, 4 CPUs e
  `Opteron_G5`. A captura QMP
  [`girotron-pae-vbe-diagctl-visible.png`](./_tools/test-results/girotron-pae-vbe-diagctl-visible.png)
  mostra `KERNEL READY`, `VM WAITING`, `ERROR=00000000` e `CR4=000006B0`;
  nenhum primeiro frame do desktop ou marcador de boot foi observado.
  Apesar do nome do prefixo, essa execução usou `-display none`: é evidência
  capturada por QMP, não um teste de janela QEMU visível.
- [x] O snapshot QMP registrou CPU 0 em `EIP=f0439876`, instrução `mov %eax,%cr4`
  em `write_cr4`, com `EAX=000406b0` e `CR4=000006b0`. Isso coincide com a
  tentativa de ativar `CR4.OSXSAVE` em `fpu_init()`/`enable_xsave_avx()`; é uma
  hipótese forte para o bloqueio, não prova de #GP nem da causa final. O buffer
  de mensagens termina após `Using LAPIC timer as tick source`; essa execução
  não contém o panic de mapeamento da pilha.
- [ ] Confirmar o bloqueio no próprio painel com execução QEMU visível e
  corrigir a parada antes de `VM INIT`. O panic histórico
  `vm: could not map stack for boot process ds (ep=6)` continua sem reprodução
  nessa candidata; desktop, teclado/rato e `SYS_AI_KERNEL_TEST: PASS` não foram
  validados.

## 2026-12-06 00:32 -03:00 — BOOT.CFG de referência e remoção da derivada VBE v13

- [x] A imagem de referência permanece
  `girotron-15b-uiW-smp-final-4cpu-ohci-yield-poll-hid-proof-pae-avx-4cpu.img`
  (SHA-256 `dfe3c28868ef183640392f3328ce0d4832af039beec18ac0cff686fedd39abc2`).
  Seu manifesto confirma `smp`, `pae` e `avx`, e BOOT.CFG SHA-256
  `1d4fad30de2cff835a90e940ac948c42c47c5a27c10ef0545c6e76cd8a4515cd`,
  idêntico ao da imagem-base HID-proof; não foi necessário alterá-lo.
- [x] Removidos somente a imagem experimental com BOOT.CFG v13
  `girotron-15b-uiW-smp-final-4cpu-ohci-yield-poll-hid-proof-v13-vbe-pae-avx-4cpu.img`
  (SHA-256 `f7e4f574d01b52cb890c57962fef69aad13839a288e29b76db904ef124983274`)
  e seu manifesto `.modules.json`. A imagem-fonte v13, a referência HID-proof e
  os logs/capturas históricos foram preservados.
- [x] A inspeção dos BOOT.CFG e dos cabeçalhos das capturas do projeto não
  encontrou um modo literal `540x680`; a captura v13 preservada reporta
  `VBE 1024x768`. A derivada v13 foi removida por ser a variante experimental
  rejeitada nesta sequência, sem afirmar que a resolução observada era 540x680.
- [ ] A validação visível da candidata de referência PAE+AVX continua pendente.
  As execuções anteriores terminaram antes de comprovar a interface; os
  resultados estão nos arquivos `_tools/test-results/girotron-uiw-*.results.txt`.

## 2026-12-06 09:10:58 -03:00 — inventário e fixação da base HID-proof

- [x] Criado [`inventario-base-hid-proof.md`](./inventario-base-hid-proof.md)
  com identidade SHA-256, BOOT.CFG, hashes/tamanhos/extensões dos 13 módulos,
  relação com a imagem-pai, teste QEMU e listagem de patches recuperada do log
  OHCI/QMP/HID. A lacuna de associação criptográfica entre essa lista de
  patches e os binários foi documentada explicitamente.
- [x] Naquele registro, a base então vigente para futuras derivações passou a ser
  `girotron-15b-uiW-smp-final-4cpu-ohci-yield-poll-hid-proof-4cpu.img`
  (SHA-256 `b0b855107e553804a3d440d7168aeed40b4ff8a9c48047c782d8a3dffa7f8e37`).
  Os builders principal, USB e SYS_AI verificam o hash e usam a mesma imagem
  como fonte do BOOT.CFG. Esse registro é histórico e foi substituído pela
  referência OHCI interrupt idle documentada no início deste arquivo.
- [x] README e `limites.md` atualizados para separar a referência vigente das
  linhas R46/v13 históricas. A base HID-proof continua com `pae=0 avx=0`; não
  se afirma que PAE, AVX ou input USB estejam aprovados.
- [x] Rastreabilidade do código: base/hash e validação de BOOT.CFG em
  [`Build-GiroTron-15b-Final-Image.sh`](./Build-GiroTron-15b-Final-Image.sh#L8);
  default e verificação antes da sincronização em
  [`Build-GiroTron-15b-UsbDrivers-Image.sh`](./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh#L27);
  origem e pin do wrapper SYS_AI em
  [`Build-GiroTron-15b-SYS-AI-v13-Safe-XHCI.sh`](./_tools/Build-GiroTron-15b-SYS-AI-v13-Safe-XHCI.sh#L5);
  declaração pública da base em [`README.md`](./README.md#L7) e
  [`limites.md`](./limites.md#L3); inventário em
  [`inventario-base-hid-proof.md`](./inventario-base-hid-proof.md#L1).---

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