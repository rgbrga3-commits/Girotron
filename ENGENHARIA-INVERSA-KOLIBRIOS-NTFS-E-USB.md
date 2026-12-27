# Engenharia inversa do KolibriOS: NTFS, USB e o arranque por pendrive

Este documento é o resultado da leitura da **fonte real** do KolibriOS
(`github.com/KolibriOS/kolibrios`, ramo `main`) para responder a três perguntas:
como fazer NTFS, como fazer USB e como mexer nisto tudo **sem estragar o
arranque por pendrive**. Cada afirmação tem o ficheiro e o tamanho verificados
na árvore.

## 0. O que existe no KolibriOS (verificado)

`kernel/trunk/fs/`:

| ficheiro | bytes | sistema de ficheiros |
|---|---|---|
| `ntfs.inc` | 122 961 | **NTFS (leitura e escrita)** |
| `ext.inc` | 133 125 | ext2/3/4 |
| `exfat.inc` | 90 860 | exFAT |
| `fat.inc` | 81 034 | FAT12/16/32 |
| `xfs.asm` + `xfs.inc` | 70 303 + 23 266 | XFS |
| `iso9660.inc` | — | ISO9660 |
| `fs_common.inc` | 3 379 | utilitários comuns (tempo BDFE) |
| `fs_lfn.inc`, `parse_fn.inc` | — | nomes longos e parsing de caminho |

`kernel/trunk/bus/usb/`: `init.inc` (9 689), `common.inc` (21 586),
`hccommon.inc` (12 578), `hub.inc` (52 726), `pipe.inc` (30 806),
`protocol.inc` (43 704), `memory.inc` (1 454).

Comparação útil: o driver NTFS inteiro do KolibriOS tem 123 KB de assembly, da
mesma ordem de grandeza que a biblioteca FAT deste projeto
(`girotron_fat.c`). É a prova de que um NTFS mínimo (e até de escrita) cabe num
sistema pequeno sem magia.

## 1. NTFS: o que o KolibriOS ensina

### 1.1 A interface que um driver tem de cumprir

No topo de `ntfs.inc` está a tabela de funções que o kernel chama (sysfunc 70):

```asm
ntfs_user_functions:
        dd      ntfs_free
        dd      (ntfs_user_functions_end - ntfs_user_functions - 8) / 4
        dd      ntfs_ReadFile
        dd      ntfs_ReadFolder
        dd      ntfs_CreateFile
        dd      ntfs_WriteFile
        dd      ntfs_SetFileEnd
        dd      ntfs_GetFileInfo
        dd      ntfs_SetFileInfo
        dd      0
        dd      ntfs_Delete
        dd      ntfs_CreateFolder
```

Leitura **e escrita** completas: criar ficheiro, escrever, truncar, apagar,
criar pasta. E uma nota de realismo no `struct NTFS PARTITION`:

```asm
Lock MUTEX   ; Currently operations with one partition
             ; cannot be executed in parallel since the legacy code is not ready.
```

Duas conclusões práticas: (a) o NTFS não precisa de ser assíncrono nem
concorrente para funcionar; (b) quem escreve tem de serializar as operações por
partição. Para o GiroTron a primeira versão deve ser **só de leitura**, com um
mutex simples por volume.
### 1.2 O modelo de dados (palavras do próprio driver)

O comentário do ficheiro é o melhor resumo que se pode ter:

```
File is a FileRecord in the $MFT.
$MFT is a file, that consists of FileRecords and starts with FileRecord of itself.
FileRecord (FILE) consists of a header and attributes.
Attribute consists of a header and a body.
Attribute's body can be inside (resident) or outside of FileRecord.
File's data is a body of $Data (80h) attribute.
FileRecords is a data of the $MFT file.
Directory is a file, that consists of index nodes.
Resident index node is always located in a body of $IndexRoot (90h) attribute.
Body of $IndexAllocation (A0h) attribute is always non resident
 and consists of IndexRecords.
IndexRecord (INDX) consists of a header and an index node.
Index node consists of a header and indexes.
Directories index $Filename (30h) attribute of all existing files.
$IndexRoot and $IndexAllocation attributes of a directory has a name — $I30.
```

### 1.3 A tabela de offsets (a parte que se copia para C)

| estrutura | campo | offset |
|---|---|---|
| record | magic ("FILE") | 0 |
| record | updateSequenceOffset | 4 |
| record | updateSequenceSize | 6 |
| FileRecord | hardLinkCounter | 0x12 |
| FileRecord | attributeOffset | 0x14 |
| FileRecord | recordFlags | 0x16 |
| FileRecord | recordRealSize | 0x18 |
| FileRecord | recordAllocatedSize | 0x1C |
| FileRecord | baseRecordReference | 0x20 |
| FileRecord | baseRecordReuse | 0x26 |
| FileRecord | newAttributeID | 0x28 |
| attribute | attributeType | 0 |
| attribute | sizeWithHeader | 4 |
| attribute | nonResidentFlag | 8 |
| attribute | nameLength | 9 |
| attribute | nameOffset | 0x0A |
| attribute | attributeFlags | 0x12 |
| attribute | attributeID | 0x14 |
| resident | sizeWithoutHeader | 0x10 |
| resident | attributeOffset | 0x14 |
| resident | indexedFlag | 0x16 |
| non-resident | firstVCN | 0x10 |
| non-resident | lastVCN | 0x18 |
| non-resident | dataRunsOffset | 0x20 |
| non-resident | attributeAllocatedSize | 0x28 |
| non-resident | attributeRealSize | 0x30 |
| non-resident | initialDataSize | 0x38 |
| $IndexRoot | indexedAttributesType | 0 |
| $IndexRoot | collationRule | 4 |
| $IndexRoot | indexRecordSize | 8 |
| $IndexRoot | indexRecordSizeClus | 0x0C |
| $IndexRoot | rootNode | 0x10 |
| IndexRecord | recordVCN | 0x10 |
| IndexRecord | recordNode | 0x18 |
| node | indexOffset | 0 |
| node | nodeRealSize | 4 |
| node | nodeAllocatedSize | 8 |
| node | nonLeafFlag | 0x0C |
| $Filename entry | fileRecordReference | 0 |
| $Filename entry | fileReferenceReuse | 6 |
| $Filename entry | indexAllocatedSize | 8 |
| $Filename entry | indexRawSize | 0x10 |
| $Filename entry | indexFlags | 0x12 |
| $Filename entry | fileCreated | 0x18 |
| $Filename entry | fileModified | 0x20 |
| $Filename entry | recordModified | 0x28 |
| $Filename entry | fileAccessed | 0x30 |
| $Filename entry | fileAllocatedSize | 0x38 |
| $Filename entry | fileRealSize | 0x40 |
| $Filename entry | fileFlags | 0x48 |
| $Filename entry | fileNameLength | 0x50 |
| $Filename entry | namespace | 0x51 |
| $Filename entry | fileName | 0x52 |

### 1.4 Filtros de listagem de pastas que se copiam tal e qual

O `ntfs_ReadFolder` do KolibriOS faz três filtros que resolvem 90% dos
problemas de "aparecem ficheiros esquisitos":

```asm
.add_entry:
; do not return DOS 8.3 names
        cmp     byte [esi+namespace], 2
        jz      .ret
; do not return system files
        cmp     dword[esi+fileRecordReference], 16
        jb      .ret
        cmp     byte [esi+fileNameLength], 0
        jz      .ret
```

Ou seja: descartar o *namespace* 2 (nomes DOS 8.3, duplicados dos nomes longos),
descartar as referências abaixo de 16 (os metaficheiros `$MFT`, `$MFTMirr`,
`$LogFile`, `$Volume`, `.`, `$Bitmap`, `$Boot`, `$BadClus`, `$Secure`,
`$UpCase`, `$Extend`) e descartar nomes vazios. Os nomes vêm em UTF-16LE e são
convertidos para UTF-8 (`uni2ansi_char`, ramo `utf8`); as entradas `.` são
sintetizadas quando o `indexFlags` diz que é pasta.

## 2. Plano de portagem para o GiroTron (NTFS, primeiro só leitura)

O alvo é um `girotron_ntfs.c` no mesmo estilo de `girotron_fat.c` (sem
dependências, testável no hospedeiro, consumido pela Eolita). Fases:

**Fase 1 — deteção e geometria.** Ler o `$Boot` (LBA 0): OEM ID `NTFS    ` nos
bytes 3..10, bytes por setor (0x0B), setores por cluster (0x0D), descritor de
suporte (0x15), total de setores (0x28), LCN do `$MFT` (0x30), LCN do `$MFTMirr`
(0x38), clusters por FileRecord (0x40, **byte assinado**: negativo = `2^-n`
bytes) e clusters por *index buffer* (0x44). São exatamente os campos que o
`struct NTFS PARTITION` do KolibriOS guarda (`sectors_per_cluster`,
`mft_cluster`, `mftmirr_cluster`, `frs_size`) — bom sinal de que a lista está
completa.

**Fase 2 — fixups e `$MFT`.** Aplicar o *update sequence* (`updateSequenceOffset`
e `updateSequenceSize` do cabeçalho do registo) a cada 512 bytes do registo;
ler o registo 0 (`$MFT`), tirar o `$DATA` (0x80) non-resident e descodificar o
runlist (VCN→LCN). Com isso passa a ser possível ler qualquer registo por
número, que é a base de tudo.

**Fase 3 — diretório raiz (registo 5).** Percorrer o `$INDEX_ROOT` (0x90,
residente, nome `$I30`); quando `nonLeafFlag` estiver posto, seguir os VCNs para
os `INDX` dentro do `$INDEX_ALLOCATION` (0xA0, non-resident, nome `$I30`),
aplicando fixups a cada `INDX`. Filtrar `namespace == 2` e
`fileRecordReference < 16`, tal como o KolibriOS faz.

**Fase 4 — ler ficheiro.** `$DATA` residente é cópia direta; non-resident usa o
runlist. Na primeira versão **recusar** com mensagem clara os atributos com os
bits de compressão (0x0001), *sparse* (0x8000) ou cifra (0x4000) — recusar é
melhor do que mostrar lixo.

**Fase 5 — integração na Eolita.** O volume NTFS passa a ser um terceiro tipo
de volume (FAT, MINIX, NTFS) com o mesmo contrato que a Eolita já usa (listar,
abrir, copiar para fora). Os campos vêm do `$Filename` 0x30:
`fileRealSize` (0x40), `fileModified` (0x20) e `fileCreated` (0x18) em FILETIME
(100 ns desde 1601-01-01), convertidos com a mesma rotina BDFE que já existe
para o FAT.

**Fase 6 — escrita (só depois de a leitura estar estável).** `$Bitmap`, bitmap
do `$MFT`, alocação de registos, inserção no índice B-tree e `$LogFile`/`$Usn`
em repouso. É onde o KolibriOS gasta os 123 KB; no GiroTron só faz sentido com
testes automáticos contra imagens `mkntfs` (o WSL tem `/usr/sbin/mkntfs`, já
verificado).

Regras que evitam desastres: nunca escrever na fase 1-5; recusar o que não se
entende (compressão, atributos invulgares) em vez de adivinhar; e testar sempre
contra uma imagem gerada por `mkntfs`, nunca contra o disco de alguém.

## 3. USB: o que o KolibriOS ensina e o que o GiroTron já tem

O GiroTron já traz `usbd` (host), `usb_storage` (BOT/SCSI) e `usb_hid`, com
UHCI/OHCI/EHCI/xHCI sincronizados pelo script de build. O KolibriOS separa a
pilha em módulos com fronteiras muito limpas, e é essa divisão que vale a pena
copiar como ideia:

| módulo | bytes | responsabilidade |
|---|---|---|
| `protocol.inc` | 43 704 | capítulo 9: descritores, SETUP, pedidos padrão |
| `hub.inc` | 52 726 | enumeração de portas e hubs, por níveis |
| `pipe.inc` | 30 806 | transferências (o "pipe" por endpoint) |
| `hccommon.inc` | 12 578 | cola comum aos controladores |
| `init.inc` | 9 689 | arranque da pilha |
| `common.inc` | 21 586 | estruturas e utilitários |
| `memory.inc` | 1 454 | alocação |

Lições concretas para o GiroTron: (1) uma fila de transferências **por pipe**,
com cancelamento — é isso que evita o clássico "o USB morre quando o pendrive é
tirado a meio"; (2) enumeração de hubs por níveis, com o mesmo código para a
raiz e para hubs externos; (3) protocolo separado da cola do controlador (o
GiroTron já faz isto no HCD, e é o que permite ter quatro controladores com o
mesmo `usbd`).

## 4. Arranque por pendrive: porque estas mudanças não o podem estragar

Os invariantes que a alteração desta ronda respeita (e que estão testados):

1. **O disco de arranque continua IDE** na validação (`-drive if=ide,index=0`).
   O AHCI entra como serviço e como disco de **dados** SATA: o caminho de
   arranque não muda.
2. **A injeção do RAM-root não toca no arranque.** O
   `replace_girotron_ramroot.py` só substitui o módulo `mod06_memory` e o
   `BOOT.CFG`; o MBR, a ISO e o código que arranca do pendrive ficam iguais.
3. **O `rc` só tenta o `ahci` depois do `at_wini` e depois do desktop**
   ("GiroTron: HDC aguardando desktop" está no log): nunca atrasa o que o
   utilizador vê.
4. **`ahci=0` / `no_ahci=1` retiram o AHCI sem timeouts** em máquinas sem SATA;
   com o driver desligado, os nós de dispositivo respondem `ENXIO` e o resto do
   sistema fica igual.
5. **`ahci0_devices` fixa as portas** (ex.: `ahci0_devices=0`) em máquinas cujo
   firmware tem portas que penduram.

Ferramentas novas para validar isto sem hardware: `--ahci` no
`Run-GiroTron-QEMU-Image.py`, `Set-GiroTron-Boot-Options.py` (injeta sysenv na
imagem) e `Dump-GiroTron-BootConfig.py` (mostra o `BOOT.CFG`).

## 6. Resultado da implementação (esta ronda)

### 6.1 NTFS: fases 1-3 (+ leitura de ficheiros)

Ficheiros novos:

* `minix/commands/girotron/girotron_ntfs.h` — contrato da biblioteca (tipos
  `gntfs_t`, `gntfs_dirent_t`, `gntfs_dir_t`, códigos de erro).
* `minix/commands/girotron/girotron_ntfs.c` — implementação: geometria, fixups,
  atributos, `$ATTRIBUTE_LIST`, runlists, `$MFT`, `$INDEX_ROOT` + `INDX`,
  UTF-16→UTF-8, leitura de ficheiros e diagnóstico.
* `_tools/tests/girotron_ntfs_host_test.c` — teste de hospedeiro.
* `_tools/Test-Girotron-Ntfs.sh` — cria volumes com `mkntfs`, semeia ficheiros
  com `ntfscp` (sem FUSE nem loop), corre o teste e cruza os resultados com
  `ntfsls`/`ntfscat`.

Resultado: `NTFS_TESTES_OK` com clusters de 4 KB e de 512 bytes, 43 ficheiros por
volume, incluindo um de 300 KB lido byte-a-byte (residente e non-residente) e
leituras em deslocamento arbitrário. O `ntfsls` independente conta os mesmos 43
ficheiros e o `ntfscat` confirma o conteúdo.

**Três armadilhas que só apareceram com volumes reais** (ficam aqui para quem
voltar a este código):

1. **`$ATTRIBUTE_LIST` (0x20).** O `mkntfs` guarda o `$INDEX_ROOT` da raiz num
   *registo de extensão* e lista-o no `$ATTRIBUTE_LIST`. Sem percorrer essa
   lista, `gntfs_dir_open` devolvia `ENOENT` na raiz de qualquer volume criado
   pelo `mkntfs` (e em muitos volumes do Windows com pastas grandes).
2. **`keyLength` da entrada de índice** é o tamanho do *corpo* do `$Filename`
   (não inclui o cabeçalho de 0x10 da entrada). Subtrair `0x10` outra vez fazia
   todos os nomes falharem a conversão e a listagem sair vazia.
3. **Os nós não-folha contêm chaves reais** (o limite superior de cada
   sub-árvore). Listar só as folhas perde exactamente esses nomes (no teste,
   3 de 43: os separadores `-12`, `-24` e `Relatorio Final 2026.bin`). A
   biblioteca emite as chaves de todos os níveis; a ordenação fica para quem
   apresenta a lista (a Eolita ordena por nome).

Ainda por fazer no NTFS: integração na Eolita (fase 5, escolher o tipo de volume
e usar `gntfs_dir_next`/`gntfs_read` como no FAT) e escrita (fase 6).

### 6.1.1 Fase 5: a Eolita escolhe o tipo de volume

O `girotron_desktop.c` passou a ter um tipo por janela
(`eolite_volume_kind[]`: `EOLITE_VOLUME_NONE/FAT/NTFS`) e um `gntfs_t` por
janela. Na montagem (`eolite_open_source`) o FAT é tentado primeiro (leitura e
escrita); se falhar, tenta-se o **NTFS só de leitura** e a mensagem diz
`NTFS (somente leitura)`. A partir daí:

* `eolite_list_ntfs()` usa `gntfs_dir_open`/`gntfs_dir_next` e preenche os
  mesmos `eolite_item_t` (o campo `cluster` passa a ser a referência do registo
  no `$MFT`); os metaficheiros ficam ocultos (`is_system`);
* `eolite_read_block()` ganhou o ramo NTFS com `gntfs_dir_find`+`gntfs_read`;
* `eolite_go_up`/`eolite_descend`/`eolite_show_parent` usam
  `eolite_volume_root()` (cluster FAT **ou** registo 5 do NTFS);
* escrita (`eolite_write_block`) devolve `-EROFS` em NTFS;
* `eolite_close_volume` faz `gntfs_unmount` quando o volume é NTFS.

Compilação: `girotron_desktop.c` com `-Wall -Wextra -Werror` pelo compilador do
MINIX, e o comando completo liga (`girotron_desktop.o` + `girotron_ntfs.o`).
O `Makefile` do comando inclui agora `girotron_ntfs.c` e o build sincroniza os
três ficheiros para a árvore MINIX.

### 6.1.3 Ensaio ponta-a-ponta (volume NTFS como fonte do Goto)

Ferramentas novas:

* `_tools/Make-GiroTron-Ntfs-Disk.sh` — cria um disco de 32 MB com MBR e uma
  partição NTFS (tipo 0x07) em LBA 2048, com três ficheiros dentro
  (`leia-me.txt`, `Copia Acentuada.txt`, `Dados da particao.bin`), e valida a
  **partição** com a biblioteca (o mesmo que a Eolita faz: abre
  `/dev/c0d1p0` e lê a partir do início do fd). Termina com `NTFS_DISK_OK`;
* `_tools/tests/make_mbr_partition.py` — escreve só o MBR (partição tipo 0x07,
  CHS com o marcador "demasiado grande", LBA no campo standard).

Receita:

```
sh _tools/Make-GiroTron-Ntfs-Disk.sh          # -> _tools/test-results/girotron-ntfs-disk.img
python _tools/Run-GiroTron-QEMU-Image.py --image <fix23.img> \
    --prefix _tools/test-results/girotron-15b-fix23-ntfs \
    --data-image _tools/test-results/girotron-ntfs-disk.img \
    --shots --sendkeys "tab,down,down,ret" --post-desktop-seconds 90
```

No Goto deve aparecer `HD c0d1p0` (a varredura passou a cobrir `c0d0..c0d3`,
antes só olhava para o primeiro disco) e, ao abri-la, a mensagem
`NTFS (somente leitura)` e a lista com os três ficheiros. A navegação usa
`..` como no FAT; abrir um ficheiro usa `gntfs_read` (o mesmo caminho do
`eolite_read_block`).

### 6.1.4 Copiar NTFS → FAT/MINIX

O clipboard ganhou o NTFS como **origem** (`eolite_origin_t.ntfs`, volume
`eolite_clip_ntfs`): `eolite_clip_open()` tenta FAT e, se falhar, NTFS;
`eolite_origin_list()` e `eolite_origin_read()` têm ramos NTFS
(`gntfs_dir_open`/`gntfs_dir_next` e `gntfs_dir_find`/`gntfs_read`), pelo que a
cópia recursiva de pastas (`eolite_copy_into`) funciona sem alterações.
Colar **em** NTFS continua a dar `-EROFS`, e o "cortar" a partir de NTFS passa a
avisar `copiado; origem NTFS e so de leitura` em vez de falhar.

### 6.1.2 Acidente a não repetir

Um `perl -i -pe "s/\r\n/\n/g"` invocado através de `powershell.exe` perdeu as
barras invertidas e o padrão chegou ao perl como `s/rn/n/g`, cortando o `r` de
todas as palavras com `rn` (`return`→`retun`, `errno`→`erno`/`eno`,
`strncmp`→`stncmp`, `girotron_ipc_learn`→`girotron_ipc_lean`). O sintoma
apareceu na compilação (`fatal error: erno.h`) e o reparo está em
`_tools/tests/fix_rn_corruption.py` (determinístico, normaliza também CRLF→LF).
Lição: nunca passar expressões com `\` através de PowerShell → WSL → bash;
usar `python3`/ficheiros de script para estas transformações.

### 6.2 USB: fila por pipe e cancelamento no `usbd`

Ficheiros alterados (no projeto e sincronizados no build):

* `minix/drivers/usb/usbd/hcd/hcd_schedule.c` — novas rotinas
  `hcd_cancel_urb()`, `hcd_cancel_original_urb()` e
  `hcd_cancel_device_urbs()` (com `hcd_device_in_subtree()`): um URB que ainda
  esteja na fila e pertença a um dispositivo removido é retirado da fila e
  concluído com `ENODEV`, em vez de ficar à espera de um escalonador que nunca
  o atenderia.
* `minix/drivers/usb/usbd/hcd/hcd_ddekit.c` — `ddekit_usb_cancle_urb()` deixou
  de ser um `USB_ASSERT(0, "URB cancellation not supported")` e passa a cancelar
  de facto o pedido do cliente.
* `minix/drivers/usb/usbd/hcd/hcd.c` — `hcd_disconnect_tree()` cancela os URB em
  fila do dispositivo (e dos seus filhos) antes de o libertar.
* `minix/drivers/usb/usbd/include/usbd/hcd_schedule.h` — interface pública do
  cancelamento.
* `_tools/Build-GiroTron-15b-UsbDrivers-Image.sh` — sincroniza os ficheiros
  acima para a árvore MINIX (mesmo mecanismo do `ahci.c`).

Provas: o `usbd` compila com `-Werror`; o log série passa a mostrar
`URB cancel: queued URBs of a removed device released` quando um dispositivo
desaparece com URB na fila; o runner ganhou `--unplug-storage-after SEGUNDOS`,
que remove o pendrive a meio por `device_del` do QMP e regista a evidência no
ficheiro de resultados.

Limitação conhecida: o URB *em curso* no momento da remoção continua a ser
concluído pelo caminho antigo (`device->urb` + `hcd_complete_urb`), que já
funcionava; o que faltava — e ficou feito — era a **fila**, que era o que
bloqueava o cliente.

### 6.3 Console: o comando `sonda`

Ficheiro: `minix/commands/girotron/girotron_desktop.c` (janela `TERM`).

`sonda` é um **comando embutido** do console: não passa pelo `/bin/sh`, logo não
pode bloquear (a lição da antiga sonda IPC, que matava o HDC). Faz, num passo:

1. **Nós de `/dev`** — `/dev/usb_disk0..3` (e partições), `/dev/c0d0..3` (e
   `p0..p3`), `/dev/pckbd`, `/dev/log`, com `stat()` (modo, `rdev`, tamanho) ou
   `AUSENTE (errno)`;
2. **Montagem directa** — o primeiro nó que existir é aberto em leitura e
   montado com `gfat_mount` e, se falhar, com `gntfs_mount`. É isto que separa
   "o nó não existe" de "o nó existe mas o conteúdo não é reconhecido";
3. **Serviços** — `girotron-{pci,at-wini,hdc-boot,hdc,usb,input,pckbd}.status`,
   com o mesmo `compact_service_status` do painel DISK;
4. **Veredicto em cadeia** — para o USB (`PCI → usbd → nó`) e para o HDC
   (`PCI → at_wini → /dev/c0d*p*`), parando na **primeira** etapa que falhou e
   dizendo qual é;
5. **Registos** — copia os mesmos ficheiros do painel DISK
   (`refresh_storage_diagnostics`), sem os repetir na janela (ficaria inundada);
6. **Gravação** — relatório completo (streaming, via `fopen`/`fprintf`, sem
   buffers grandes) em `/var/run/girotron-clipboard.txt`, que vive na RAM.

Persistência e paste: o relatório fica no **clipboard** e o resumo em memória
(`sonda_report`). Fechar a janela do console ou carregar em LIMPAR **não** o
perde (o `console_reset` volta a mostrar `[sonda guardada em memoria]`). No
Eolita, **F11** sem nada marcado chama `eolite_paste_clipboard_text()`, que
escreve o clipboard como `sonda.txt` (ou `sonda-N.txt` se existir) via
`eolite_write_block` — funciona em FAT e MINIX, e em NTFS dá `-EROFS` com
mensagem.

### 6.4 Foco por TAB e permuta com ALT+TAB

* **TAB no console** percorre os quatro botões
  (`EXECUTAR → LIMPAR → COPIAR → SONDA`), com o botão focado desenhado a cor
  viva; **ENTER** com a linha de comando vazia activa o botão focado, com texto
  executa o comando (o `sonda` continua a ser detectado mesmo com espaços a
  mais). O clique do rato também passa a deixar o foco no botão clicado.
* **ALT+TAB** permuta as janelas abertas: o estado de ALT é seguido em
  `handle_key` (antes do filtro de `INPUT_PRESS`, porque a libertação também
  conta) e `cycle_window()` desce na pilha `z_order` chamando `raise_window()`,
  que é o mesmo caminho do clique — sem estado paralelo de foco.

### 6.5 Banco de imagens NTFS (preparação da escrita — fase 6)

* `_tools/Make-GiroTron-Ntfs-Bank.sh` → `_tools/tests/ntfs_bank.py make`:
  cria `_tools/test-results/ntfs-bank/` com uma imagem por **cada** tamanho de
  cluster aceite pelo `mkntfs` (512…65536) e com os perfis que um escritor tem
  de enfrentar: `vazio`, `simples`, `nomes` (nomes longos/acentos), `muitos`
  (300 ficheiros → crescimento do `$MFT` e índices), `grande` (8 MiB) e `cheio`
  (~90% ocupado → caminho `ENOSPC`);
* `_tools/Verify-GiroTron-Ntfs-Bank.sh` → `... verify`: confere cada imagem com
  a **biblioteca do GiroTron** (montagem/listagem), com o `ntfsls -f -l -R`, com
  o `ntfscat` (tamanho **e** `sha256` de cada ficheiro esperado) e com
  `ntfsfix -n`. Termina em `NTFS_BANK_OK`;
* o manifesto (`manifest.json`) guarda a geometria real lida pelo `ntfsinfo`
  (cluster, registo, índice, clusters livres) e a lista de ficheiros esperados,
  que é o que uma escrita tem de preservar.



### 6.6 NTFS fase 6: a escrita (ficheiros novos, crescer, substituir, apagar)

Ficheiros: `minix/commands/girotron/girotron_ntfs.{c,h}` (a biblioteca), o teste
de hospedeiro e dois comandos novos em `_tools/`.

**Contrato.** A escrita só existe depois de `gntfs_mount_rw()` (que recusa um
volume sujo, com o `$Volume::$VOLUME_INFORMATION` a pedir chkdsk) e recusa tudo
o que não sabe fazer: `$ATTRIBUTE_LIST`, atributos comprimidos/sparse/cifra e os
índices que já saíram do `$INDEX_ROOT` residente. Nada é escrito "a meio".

**O que uma criação escreve, e só isso:**

1. `$MFT::$BITMAP` — escolhe um registo livre (a partir do 16) e marca-o. Se não
   houver nenhum, o `$MFT` **cresce**: aloca-se um cluster, acrescenta-se a
   corrida ao `$DATA` do registo 0, alarga-se o bitmap do `$MFT` e atualiza-se o
   `$MFTMirr` (é o caminho do `gntfs_mft_extend`).
2. `$Bitmap` — os clusters dos dados, quando o `$DATA` não é residente. O
   alocador procura clusters livres seguidos em blocos de 512 bytes de bitmap (com
   uma dica do último sítio usado) e marca-os.
3. O registo `FILE` novo: cabeçalho com `update sequence` (fixups escritos de
   verdade, ao contrário da leitura), `$STANDARD_INFORMATION` (com o
   `security_id` herdado do diretório), `$FILE_NAME` (com o `mft_record_number`
   no cabeçalho) e `$DATA` (residente até 700 bytes, senão uma corrida de
   clusters).
4. O `$INDEX_ROOT`/`$INDEX_ALLOCATION` do diretório: desce-se pelos sub-nós até à
   folha que cobre o nome e insere-se a entrada `$Filename` por ordem (collation
   de maiúsculas própria), com o `fileReference` **incluindo o número de
   sequência** (é o que faz o ntfs-3g aceitar a entrada).
5. Ao crescer um ficheiro, o `$Filename` do *índice* é atualizado também
   (`gntfs_index_patch_sizes`): o ntfsls/ntfscat mostram os tamanhos da cópia que
   vive no índice, não do registo.

**Segurança dos caminhos difíceis.** Em vez de gravar algo que outra
implementação não consiga ler, a biblioteca recusa com `-ENOTSUP`/`-ENOSPC`:

* índices com **várias folhas** cujo separador do pai teria de ser reescrito (o
  nome não cai dentro do intervalo declarado da folha) e folhas já cheias
  (dividir um nó exige `$INDEX_ALLOCATION` novo + `$BITMAP` do índice — ver §6.7);
* `$ATTRIBUTE_LIST` e atributos comprimidos/sparse/cifrados.

**API**: `gntfs_mount_rw`, `gntfs_write_file` (offset, `create`, devolve bytes),
`gntfs_delete_file`, `gntfs_create_dir` (§6.7) e `gntfs_free_clusters`.

**Testes** (todos no host, com o ntfs-3g como segunda implementação):

* `_tools/Test-Girotron-Ntfs.sh` — a ronda de leitura de sempre mais uma ronda de
  escrita (`ntfs_test <imagem> <pasta> <n> write`), com o `ntfscat` a comparar o
  conteúdo criado com um ficheiro esperado e o `ntfsfix -n` no fim.
* `_tools/Test-Girotron-Ntfs-Escrita.sh` — **antes e depois** sobre as 14 imagens
  do banco: `ntfsfix -n` antes, a ronda de escrita, `ntfsfix -n` depois,
  `ntfscat` dos dois ficheiros que ficam (iguais ao esperado, incluindo nomes com
  espaços) e `ntfscmp` a listar o que mudou (registos do `$MFT`, `$Bitmap`, o
  índice). Termina em `NTFS_ESCRITA_OK`.
* Rasto opcional: compilar com `-DGNTFS_DEBUG_WRITE` (grita os passos da escrita)
  e `_tools/tests/dump_runs.py` / `dump_index.py` para despejar runlists e nós de
  índice sem depender do ntfs-3g.

**Resultado desta ronda**: ver §6.7 — os dois caminhos que aqui faltavam (runlist
com mais de uma corrida e a imagem `c2048`) ficaram resolvidos, e a ronda de
escrita passou a 14 de 14 imagens.



### 6.7 Os pontos críticos que faltavam, e o NTFS a escrever no Eolita

Esta ronda fechou os três bloqueios que impediam "montar e copiar" num volume
NTFS real: o runlist com mais de uma corrida, o crescimento do `$MFT` quando o
mkntfs deixa o bitmap fora do registo, e a criação de pastas. No fim, o Eolita
passou a montar NTFS em escrita a pedido e a colar lá (F8/F11/F12).

#### 6.7.1 Runlist: o ntfs-3g exige campos do mesmo tamanho em todas as corridas

O que se sabia: runlists de uma corrida funcionavam, runlists de duas corridas
com campos de 1 byte também, mas qualquer runlist com um campo de 2 bytes dava
`ntfscat` de **0 bytes** e `ntfsinfo -v` a dizer `Error: couldn't decompress
runlist`. Os campos pareciam certos, e o `dump_runs.py` descodificava-os bem —
porque usava a mesma convenção do codificador.

Método: `_tools/tests/patch_runs.py` reescreve o runlist de um registo (com as
fixups certas) e `_tools/try-runs.sh` / `try-nibbles.sh` / `try-uniform.sh`
experimentam variantes, com um ficheiro de **uma** corrida escrito pelo `ntfscp`
(1024 clusters @ LCN 10243) para isolar a regra:

| runlist | campos | `ntfscat` |
|---|---|---|
| `22 00 04 03 28` (do ntfscp) | 2 / 2 | 1048576 ✓ |
| `33 00 04 00 03 28 00` | 3 / 3 | 1048576 ✓ |
| `12 00 04 03 28` | 1 / 2 | 0 ✗ |
| `21 00 04 03 28` | 2 / 1 | 0 ✗ |
| `11 96 2e 22 64 00 ca 00` (mistura por corrida) | 1/1 e 2/2 | 0 ✗ |
| `22 96 00 2e 00 22 64 00 ca 00` | 2/2 e 2/2 | 512000 ✓ |

Conclusão: a especificação permite tamanhos diferentes por corrida, mas o
ntfs-3g 2021.8.22 só descodifica quando **todos os campos do runlist** têm o
mesmo tamanho. O codificador passou a fazer duas passagens: a primeira calcula a
largura mínima de cada corrida (com o bit de sinal do deslocamento), a segunda
escreve tudo com a maior largura encontrada — `0x11`, `0x22`, `0x33`…, nunca
`0x12`.

Isto resolveu a `ntfs-simples-16m-c2048` (o mistério que ficou de rondas
anteriores) e a `c1024`, e permitiu levantar a recusa do crescimento: um
ficheiro pode agora crescer para uma corrida nova (incluindo uma com
deslocamento **negativo**, quando a alocação nova fica antes da última — o
cenário `restart` da sonda força isso ao remontar o volume).

#### 6.7.2 Crescer o `$MFT` quando o bitmap vive fora do registo

O `mkntfs` deixa o `$MFT::$BITMAP` **non-resident** (data size 8 bytes, allocated
size 1 cluster): o bit do registo novo continua no mesmo byte, mas o atributo
tem runlist. O caminho antigo respondia `-ENOTSUP` e o 9.º ficheiro de uma pasta
num volume de 16 MB falhava. Agora o `gntfs_mft_extend`:

1. lê as corridas do bitmap e o seu `allocated_size`;
2. se o valor cresceu para além do espaço reservado, aloca clusters e junta a
   corrida (ou estende a última);
3. traz o bitmap para memória, **limpa os bits dos registos novos**, grava-o de
   volta e reescreve o registo 0 com o `$DATA` e o `$BITMAP` (residente ou não,
   como estava).

Dois enganos pelo caminho, ambos apanhados pelo próprio ntfs-3g: o runlist do
bitmap só era codificado quando havia cluster novo (sem isso o atributo saía
com `ff ff ff ff` no lugar do runlist e o ntfs-3g dizia `Corrupt non resident
attribute 0xb0 in MFT record 0`), e o erro era devolvido como `-EINVAL` sem
libertar o cluster alocado.

#### 6.7.3 Pastas: `gntfs_create_dir`

Uma pasta vazia é um registo `FILE` com `flags = IN_USE|DIRECTORY`, sem `$DATA`,
com `$STANDARD_INFORMATION` e `$FILE_NAME` marcados como diretório (0x10000000) e
um `$INDEX_ROOT` (`$I30`) folha só com a entrada de fim. O valor do
`$INDEX_ROOT` é dimensionado pelo espaço que sobra no registo (até ao tamanho do
bloco de índice), para as primeiras entradas caberem sem crescer nada; o campo de
1 byte "clusters por bloco de índice" sai positivo ou negativo conforme o bloco
seja maior ou menor do que o cluster.

Prova (cenário `mkdir` da sonda): criamos `/Nova Pasta`, escrevemos
`dentro.txt` lá dentro, o `ntfsls` do ntfs-3g lista os dois e — o teste mais
duro — o **`ntfscp` escreve um ficheiro dentro da nossa pasta** sem uma queixa.

#### 6.7.4 O NTFS a escrever no Eolita (F8, F11, F12)

O explorador (`girotron_desktop.c`) já lia NTFS (fase 5) e já copiava de NTFS
para FAT/MINIX. O que faltava era o sentido contrário, com três regras:

1. **Montar em escrita é um pedido explícito.** `F8` chama
   `gntfs_mount_rw()` no volume NTFS da janela e volta a leitura se o volume
   estiver sujo (`-EROFS`) — a janela nunca fica sem volume. Sem F8, toda a
   escrita responde `-EROFS` e a mensagem sugere a tecla.
2. **O volume de arranque nunca entra aqui.** O RAM-disk (backend MINIX, lido
   pelo libc) é o volume de arranque e não passa pela biblioteca NTFS; a
   biblioteca só vê dispositivos de bloco (`/dev/usb_disk*`, `/dev/c0d*`). A
   mensagem de F8 nesse caso é explícita.
3. **O caminho de escrita é o mesmo do FAT.** `eolite_write_block`,
   `eolite_mkdir_at`/`eolite_mkdir_item`, `eolite_remove_item`,
   `eolite_create_file` e `eolite_write_text` ganharam o ramo NTFS, pelo que
   `F11` (colar), `F6` (nova pasta), `F9/F10` (marcar) e `Del` funcionam igual
   em FAT, MINIX e NTFS. Copiar uma pasta para NTFS cria a pasta com
   `gntfs_create_dir()` e desce nela; ficheiros grandes crescem por blocos de
   4 KB (é o que exercita o caminho do §6.7.1).

Para o *texto*, `F12` copia o conteúdo do ficheiro marcado para o **clipboard do
sistema** (`/var/run/girotron-clipboard.txt`, o mesmo que o console e a sonda
usam). `F11` sem nada marcado no Eolita escreve esse clipboard como ficheiro na
pasta atual — que é como um relatório da `sonda` ou um texto copiado chega a um
pendrive NTFS.

O que continua a não existir em NTFS (e o Eolita diz porquê, sem estragar nada):
**renomear** (`F2`, `-ENOTSUP`) e colar num diretório cujo índice já tem várias
folhas ou a folha cheia (§6.7.5).

#### 6.7.5 O que fica para a próxima (índice)

O único limite funcional que resta no dia-a-dia é o **índice do diretório**: a
inserção recusa (a) nomes que obrigariam a reescrever o separador do pai numa
árvore de várias folhas, e (b) folhas cheias (`-ENOSPC`). Dividir um nó exige
alocar um bloco de índice (`$INDEX_ALLOCATION` novo + bit no `$BITMAP` do
índice), mover metade das entradas e acrescentar o separador ao pai — e, se o pai
for o `$INDEX_ROOT` residente, crescer o registo. Fica documentado como o passo
seguinte; até lá a recusa é segura (`ntfsfix -n` limpo em todos os cenários).

#### 6.7.6 Ferramentas e comandos desta ronda

| comando | para que serve |
|---|---|
| `sh _tools/Test-Girotron-Ntfs.sh` | suite de leitura + ronda de escrita (`NTFS_TESTES_OK`) |
| `sh _tools/Test-Girotron-Ntfs-Escrita.sh` | antes/depois nas 14 imagens do banco (`NTFS_ESCRITA_OK (14 imagens)`) |
| `sh _tools/Probe-Girotron-Ntfs-Escrita.sh [cenário]` | força `runs`, `restart`, `manyruns`, `bigdir`, `mkdir`, `reserve` e mostra o runlist e o veredicto do ntfs-3g |
| `sh _tools/Probe-Girotron-Ntfs-Uma-Imagem.sh <img>` | corre a ronda de escrita sobre uma imagem do banco e guarda-a para inspeção |
| `sh _tools/Compile-GiroTron-Eolita.sh` | compila `girotron_ntfs.c`, `girotron_desktop.c` e `girotron_fat.c` com o compilador do MINIX e falha em qualquer aviso nosso |
| `sh _tools/Verify-GiroTron-Final-Image.sh` | extrai o RAM-root da imagem e confirma que o Eolita embarcado tem as mensagens novas (F8/F11/F12) |
| `_tools/tests/dump_runs.py`, `dump_bitmap.py`, `find_multirun.py`, `dump_index_root.py`, `patch_runs.py` | ler/experimentar estruturas NTFS sem o ntfs-3g |

### 6.8 Primeiro ensaio em disco real: porque é que o ficheiro desaparecia

O ensaio em HDC real (volume FAT32 e volume NTFS do disco interno) deu três
sintomas distintos. Nenhum era do sistema de ficheiros: eram do *caminho até ao
prato* e do ecrã.

#### 6.8.1 O `sonda.txt` aparecia e desaparecia no arranque seguinte

Sintoma: F11 colava o relatório da sonda no FAT32, a listagem mostrava-o (a
listagem é relida do disco, logo o setor de diretório *chegou* ao dispositivo) e
depois de reiniciar já não estava lá.

Causa: **o cache de escrita do próprio disco**. O `at_wini` (o driver que serve
o disco nesta máquina — o `girotron-ramdisk-storage-deferred.patch` arranca
`/bin/service -c up /service/at_wini -dev /dev/c0d0`) e o `ahci` só mandam o
comando ATA `FLUSH CACHE` em dois momentos:

| onde | quando |
|---|---|
| `ahci_close()` (linha 2609) | quando o último `close()` do dispositivo acontece |
| caso `DIOCFLUSH` (linha 2697, e 2095 no `at_wini`) | quando alguém o pede |

e o `w_do_close()` do `at_wini` **não** faz flush nenhum. O Eolita mantém o
dispositivo aberto durante toda a sessão, por isso um reset (ou desligar a
fase) deitava fora tudo o que estava no cache do disco. O `DIOCFLUSH` está
declarado em `sys/ioc_disk.h` como `_IO('d', 8)` e é o único pedido que o
utilizador pode fazer.

Correção: `eolite_flush_volume()` no fim de **cada** operação do utilizador
(colar ficheiro/pasta, criar pasta, criar ficheiro, gravar texto com F4, apagar
com Del e o F5), `eolite_flush_fd()` antes de fechar o volume da janela e o
volume do clipboard (é onde o "cortar" escreve), e `sync()` no backend MINIX.
Não se faz flush por bloco de 4 kB de propósito: uma cópia de 20 MB faria 5000
`FLUSH CACHE` e levaria minutos.

Nota que isto é ortogonal à biblioteca: o `gfat_write`/`gntfs_write_*` escrevem
sempre direto no descritor (`lseek`+`write`), sem cache em memória. O que
faltava era mesmo dizer ao disco para esvaziar o *dele*.

#### 6.8.2 O F5 "interrompia a interface" do Eolita

`eolite_list_key()` já tratava o F5 como *atualizar* (`eolite_needs_refresh`),
mas o `handle_key()` do desktop capturava o F5 **antes** de o entregar à janela
e limitava-se a minimizá-la para o dock. Ou seja: dentro do explorador, o F5 fazia
uma coisa que ninguém pediu (fazer desaparecer a janela) e nunca chegava a
atualizar nada — a "interface que morre".

Correção: no Eolita o F5 é do explorador e faz *atualizar e gravar* (flush);
nos outros aplicativos continua a minimizar. E o dock passou a guardar a janela
minimizada (`dock_restore_slot`), para o ENTER/clique voltar exactamente àquela
janela — com o mesmo volume e a mesma pasta — em vez de abrir uma nova (o que
também parecia uma interface perdida).

#### 6.8.3 O NTFS nunca ficava em escrita, e não havia como saber porquê

Sintoma: o volume NTFS montava (leitura) e listava, mas o F8 não activava a
escrita e o F11 não criava ficheiro nenhum; a mensagem era um `erro -30`/`-95`.

Como não há hardware na bancada de ensaio, o que faltava era **evidência**: um
diagnóstico que diga qual das causas possíveis é. Foram acrescentados:

* `gntfs_last_error(fs)` — motivo em texto do último erro da biblioteca, posto
  em todos os pontos de recusa (volume sujo, `$Bitmap` fora dos limites, índice
  do diretório com várias folhas, folha cheia, registo do `$MFT` sem espaço,
  `$ATTRIBUTE_LIST`, atributo comprimido, ...). O Eolita mostra-o no F8, no F11
  e em qualquer criação que falhe;
* `gntfs_error_name(code)` — "EROFS"/"ENOTSUP", para as mensagens curtas;
* `gntfs_volume_dirty(fs, &dirty)` — lê o bit *dirty* do
  `$Volume::$VOLUME_INFORMATION` (atributo 0x70): e o motivo mais frequente de recusa num
  disco que passou pelo Windows (desligar à força, Fast Startup, hibernação);
* uma secção nova na sonda, **ESCRITA (prova que não altera o volume)**, que por
  cada volume detectado mostra: se abre em `O_RDWR`, se o `DIOCFLUSH` funciona,
  se o `$Volume` está sujo e se o `gntfs_mount_rw` aceita o volume (com o
  motivo, quando não aceita). Não escreve um único byte;
* a sonda passou a ler `/dev/kbdmux` e `/dev/mousemux` (os nós que o desktop
  abre de facto) e a dizer que a ausência de `/dev/pckbd` não impede nada — o
  `pckbd` só serve o console do kernel. O mesmo para o estado dos serviços
  `hdc`/`hdc-boot`: o Eolita fala directamente com o driver de disco, por isso
  esses ficheiros de estado não impedem a leitura nem a escrita.

Além disso, o `eolite_open_source()` deixou de forçar `gfat_mount(..., 1, ...)`
quando o dispositivo só abriu em leitura (o `at_wini`/`ahci` podem estar com
`FLAG_READONLY`, e nesse caso o `O_RDWR` falha com `EACCES`): agora o volume
aparece honestamente como "(somente leitura)" e a escrita responde `-EROFS` em
vez de falhar a meio.

#### 6.8.4 O que ficou verificado no hospedeiro

* Cenário novo no `Test-Girotron-Ntfs.sh`: **volume sujo**. O
  `_tools/tests/set_volume_dirty.py` marca o bit *dirty* na imagem (parser
  próprio: boot sector → `$MFT` → registo 3 → atributo 0x70) e o teste confirma
  que `gntfs_volume_dirty` o vê, que o `gntfs_mount_rw` recusa com `-EROFS` e
  que o motivo menciona o flag; no fim o flag é limpo e o `ntfsfix -n` confirma
  que o volume continua bom.
* Novas verificações no teste host: `gntfs_last_error` explica a recusa de
  escrita sem `mount_rw`, e `gntfs_volume_dirty` concorda com o valor do
  `mkntfs` (limpo).
* `_tools/tests/ntfs_volume_dump.c` — despeja os atributos e o valor 0x70 do
  registo 3 de uma imagem/dispositivo: serve para ver num volume real se está
  sujo, sem o montar.
* Baterias completas: `NTFS_TESTES_OK`, `NTFS_ESCRITA_OK (14 imagens)`,
  `FAT32_TESTES_OK`, compilação MINIX sem avisos nossos.

#### 6.8.5 Como confirmar na máquina

1. Abrir o console (janela T ou F2) e correr `sonda`; ler a secção
   **ESCRITA** do relatório:
   * `O_RDWR falhou (...)`: o driver tem o disco em somente leitura — não é o
     Eolita;
   * `NTFS $Volume: MARCADO SUJO`: correr o `chkdsk` no Windows (e desligar o
     Fast Startup);
   * `NTFS escrita recusada: -95 (ENOTSUP) - indice do diretorio em arvore ...`:
     é a limitação conhecida do §6.7.5 (dividir nós do índice); copiar para uma
     pasta nova funciona sempre, porque a pasta nova tem índice residente vazio;
   * `NTFS escrita: OK`: o F8 tem de funcionar; se não funcionar, a mensagem do
     F8 diz agora exactamente o que falhou.
2. Escrever o relatório para o disco com F11 e premir **F5** antes de reiniciar:
   o F5 grava o cache do disco (`FLUSH CACHE`) e a barra mostra
   "atualizado: cache do disco gravado".

## 7. Próximos passos

1. ~~`girotron_ntfs.c` fases 1-3 com testes no hospedeiro contra `mkntfs`~~ —
   feito (`_tools/Test-Girotron-Ntfs.sh`, `NTFS_TESTES_OK`).
2. ~~Fase 4 (ler ficheiro)~~ e ~~copiar de NTFS para FAT/MINIX na Eolita~~ —
   feito (§6.1.4).
3. ~~USB: fila por pipe com cancelamento no `usbd` do GiroTron~~ — feito (§6.2).
4. ~~Fase 6: `$MFT` + `$Bitmap` para ficheiros residentes e clusters livres~~ —
   feito (§6.6 e §6.7): 14 de 14 imagens do banco, incluindo a `c2048`.
5. ~~Runlist com mais de uma corrida~~ — feito (§6.7.1): a regra que faltava era
   a **largura uniforme dos campos** em todas as corridas, que o ntfs-3g exige.
   **Falta**: dividir folhas do índice (`$INDEX_ALLOCATION` novo + `$BITMAP` do
   índice, §6.7.5), o `$ATTRIBUTE_LIST` e renomear em NTFS.
6. ~~Ligar a escrita ao Eolita (F8 monta em escrita, F11 cola, F12 copia texto)~~
   — feito (§6.7.4).
7. Correr a `sonda` numa máquina com o pendrive desligado a meio e arquivar o
   `sonda.txt` resultante como linha de base dos bloqueios reais.
8. ~~Ensaio ponta-a-ponta na Eolita com a sequência de teclas actualizada~~ —
   compila e liga (§6.7.6); falta o ensaio num pendrive NTFS real, que é o único
   sítio onde o `ahci`/`usb_storage` entram na equação.
9. ~~Escrita no HDC real: o ficheiro aparecia e desaparecia, o F5 matava a
   janela, o NTFS nunca ficava em escrita~~ — resolvido em três frentes
   (§6.8): `FLUSH CACHE` no fim de cada operação, o F5 devolvido ao explorador e
   diagnóstico com motivo em texto (incluindo o flag *dirty* do `$Volume`).
   **Falta**: ler a secção **ESCRITA** da sonda na máquina real e, se ela disser
   `-ENOTSUP ... arvore`, implementar a divisão de nós do índice (§6.7.5).
10. **Dividir nós do índice do diretório**: alocar um registo INDX novo (e o
    `$BITMAP` do índice), mover metade das entradas, escrever o separador no pai
    (e crescer o `$INDEX_ROOT` residente quando o pai é a raiz). É o único
    bloqueio que sobra para o NTFS ser um sistema de ficheiros completo na
    escrita; até lá a recusa é explícita e segura.
11. Renomear em NTFS (`gntfs_rename`, hoje `-ENOTSUP` no Eolita) e o
    `$ATTRIBUTE_LIST` quando os atributos de um ficheiro não cabem no registo.

4. Escrita NTFS: só com um banco de imagens `mkntfs` e verificação externa.---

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