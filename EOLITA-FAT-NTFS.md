# Eolita FAT32/NTFS — estado de arte verificado

> Escopo histórico: os resultados abaixo pertencem às imagens e testes citados
> em cada seção. A montagem FAT/NTFS não foi validada na imagem R46. Não trate
> testes de biblioteca/host nem os resultados uiL/uiT/uiU/uiV como prova de
> montagem na R46. Estado vigente: [limites.md](./limites.md).

Referência: **`_tools/downloads/girotron-15b-uiL-key1-20261201.img`**
(SHA-256 `4885ad081c6537bd75734a7711b4bb73621a7e405fc262f4fb973e29954678b3`).

Este documento fixa **os moldes exatos** que fazem o Eolita montar e escrever
em FAT12/16/32 e ler NTFS — e que ficheiros do código-fonte os contêm.

---

## 1. Como se provou que o código do projeto é o da imagem

1. RAM-root extraída do `mod06_memory`:

```sh
python3 _tools/Extract-GiroTron-RamRoot.py \
    _tools/downloads/girotron-15b-uiL-key1-20261201.img /tmp/uiL-root.mfs
# declared ramroot : 335544320 bytes
```

2. Binário do Eolita retirado da RAM-root por carving de ELF:

```sh
python3 _tools/Carve-GiroTron-Eolita.py /tmp/uiL-root.mfs /tmp/uiL-elf2
# elf-03dbf000 size=429132
# sha256=8c169509a7b50cf2f904530e264ff31859f2acc36afbb1f50d3405917ea15421
```

3. Comparação de strings: a lista **“só na imagem” está vazia** — a imagem não
   tem uma única mensagem que o código atual não tenha. As strings extra do
   lado do build são metadados do compilador (`.text`, `.bss`,
   `$NetBSD: crt0.S…`), removidos pelo `strip -x` da imagem.

4. Datas (relógio Windows), que fecham a prova:

```text
2026-12-01 19:13:05  minix/commands/girotron/girotron_desktop.c
2026-12-01 16:18:13  minix/commands/girotron/girotron_fat.c
2026-12-01 16:09:30  minix/commands/girotron/girotron_fat.h
2026-12-01 19:16:46  _tools/downloads/girotron-15b-uiL-key1-20261201.img
```

A imagem foi construída **depois** da última alteração aos fontes do Eolita e
não houve alteração posterior: o que está na imagem é o que está no projeto.

---

## 2. Os moldes do Eolita que fazem FAT/NTFS funcionar

### 2.1 Catálogo de fontes — `girotron_desktop.c`

```c
#define EOLITE_SOURCES_MAX 40
```

`eolite_scan_sources()` acrescenta a RAM-disk (backend MINIX), as partições
`c0d0..c0d3` e **todas** as partições `usb_disk0..usb_disk3`, antes de considerar
o nó do disco inteiro (no nó do disco inteiro está o MBR, não um BPB). O nó do
disco inteiro só entra como fallback para um volume superfloppy sem partições.
A varredura é repetida a cada atualização F5 e elimina fontes duplicadas.
Assim, dispositivos cujos nós aparecem depois da primeira abertura do Eolita
passam a ser descobertos na próxima atualização.

**Porque importa:** com `EOLITE_SOURCES_MAX 8`, RAM + quatro partições SATA
enchiam o catálogo e as fontes USB nunca apareciam no Goto — uma das causas de
“os discos montados desapareceram”. O limite atual 40 acomoda 16 partições
ATA, até 16 partições USB e a RAM-disk.


### 2.2 Escolha do sistema de ficheiros — `eolite_open_source()`

FAT é tentado primeiro (leitura/escrita); NTFS é o recurso (só leitura):

```c
eolite_volume_fd[slot] = open(source->device, O_RDWR);
if (eolite_volume_fd[slot] < 0) {
    eolite_volume_writable_fd[slot] = 0;
    eolite_volume_fd[slot] = open(source->device, O_RDONLY);
}
result = gfat_mount(&eolite_volumes[slot], eolite_volume_fd[slot],
    eolite_volume_writable_fd[slot], 0);
if (result != 0) {
    gfat_unmount(&eolite_volumes[slot]);
    close(eolite_volume_fd[slot]);
    eolite_volume_fd[slot] = open(source->device, O_RDONLY);
    if (eolite_volume_fd[slot] >= 0)
        result = gfat_mount(&eolite_volumes[slot], eolite_volume_fd[slot], 0, 0);
}
if (result == 0) {
    eolite_volume_kind[slot] = EOLITE_VOLUME_FAT;
} else {
    gntfs_unmount(&eolite_ntfs_volumes[slot]);
    if (eolite_volume_fd[slot] >= 0)
        close(eolite_volume_fd[slot]);
    eolite_volume_fd[slot] = open(source->device, O_RDONLY);
    if (eolite_volume_fd[slot] >= 0)
        ntfs_result = gntfs_mount(&eolite_ntfs_volumes[slot],
            eolite_volume_fd[slot], 0);
    if (ntfs_result != 0) {
        eolite_close_volume(slot);
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "%.20s FAT=%d NTFS=%d", source->device, fat_result,
            ntfs_result);
        return -1;
    }
    eolite_volume_kind[slot] = EOLITE_VOLUME_NTFS;
}
eolite_volume_open[slot] = 1;
window->eolite_cluster = eolite_volume_root(slot);
```

Regras: FAT com escrita ⇒ FAT; FAT que não escreve ⇒ FAT em leitura; não é FAT
⇒ NTFS em leitura; nem um nem outro ⇒ a mensagem preserva os dois códigos:
`FAT=n NTFS=n`.

### 2.3 Navegação por caminho — `eolite_goto()`

O backend manda; **nunca** se procura caminho NTFS com a biblioteca FAT:

```c
if (eolite_ntfs_backend(slot)) {
    gntfs_dirent_t ntfs_entry;
    if (gntfs_dir_find(&eolite_ntfs_volumes[slot],
            (uint64_t)window->eolite_cluster, target,
            &ntfs_entry) != 1 || !ntfs_entry.is_dir) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "caminho NTFS invalido: %s", target);
        return;
    }
    child_cluster = (uint32_t)ntfs_entry.mft_ref;
} else {
    gfat_dirent_t entry;
    if (gfat_lookup(&eolite_volumes[slot], window->eolite_cluster,
            target, &entry) != 0 ||
        (entry.attr & GFAT_ATTR_DIRECTORY) == 0) {
        snprintf(window->eolite_message, sizeof(window->eolite_message),
            "caminho FAT invalido: %s", target);
        return;
    }
    child_cluster = entry.first_cluster;
}
```

### 2.4 Fecho do volume — `eolite_close_volume()`

**Este é o molde que corrigiu a montagem.** Cada backend só toca nos seus
objetos:

```c
if (eolite_volume_open[slot]) {
    is_ntfs = eolite_ntfs_backend(slot);
    if (is_ntfs) {
        gntfs_unmount(&eolite_ntfs_volumes[slot]);
    } else {
        (void)gfat_sync(&eolite_volumes[slot]);
        gfat_unmount(&eolite_volumes[slot]);
    }
    eolite_volume_open[slot] = 0;
}
eolite_volume_kind[slot] = EOLITE_VOLUME_NONE;
if (eolite_volume_fd[slot] >= 0) {
    eolite_flush_fd(eolite_volume_fd[slot]);
    close(eolite_volume_fd[slot]);
    eolite_volume_fd[slot] = -1;
}
```

### 2.5 Fecho de transação — `eolite_flush_volume()`

Ordem obrigatória: **FSInfo → FLUSH CACHE → bit de encerrado limpo**:

```c
result = gfat_sync(&eolite_volumes[slot]);        /* grava o FSInfo */
if (result != 0) return result;
result = eolite_flush_fd(eolite_volume_fd[slot]); /* DIOCFLUSH = FLUSH CACHE */
if (result != 0) return result;
result = gfat_mark_clean(&eolite_volumes[slot]);  /* ClnShutBit em FAT[1] */
if (result != 0) return result;
```

`eolite_flush_fd()` devolve o resultado do `ioctl(DIOCFLUSH)`; um erro de
sincronização deixa de ser escondido do utilizador.

### 2.6 Garantias da biblioteca FAT — `girotron_fat.c`

Escrita curta passa a erro **persistente** (o volume nunca fica “limpo” depois):

```c
wrote = write(fs->fd, buffer, bytes);
if (wrote < 0 || (size_t)wrote != bytes) {
    fs->io_error = wrote < 0 ? -errno : -EIO;
    return fs->io_error;
}
```

e `gfat_sync()`/`gfat_mark_clean()` começam por devolver `fs->io_error`.

Dados sem entrada de diretório **não** são sucesso:

```c
result = dirent_update(fs, entry);
if (result != 0)
    return result; /* Data without its directory entry is NOT a saved file. */
```

Fronteira de fim de diretório — o bug que escondia ficheiros do Windows. Uma
entrada `0x00` termina o diretório **inteiro**, não só o setor; ao passar para
o setor seguinte, a cauda por usar é marcada como apagada (0xE5):

```c
/* A 0x00 entry terminates the entire directory, not just this
 * sector. When moving to the next sector, turn the unused tail
 * into deleted entries so Windows can reach the new group. */
for (index = offset; index < fs->bytes_per_sector;
        index += GFAT_DIRENT_SIZE)
    tail[index] = 0xE5;
```

### 2.7 Prova no dispositivo antes de dizer “gravado”

Depois de escrever, o Eolita relê por uma ligação própria (só FAT), deixa o
volume como o Windows o deixa e publica o veredicto em
`/var/run/girotron-fat-verify.log`:

```text
ficheiro=<nome> bytes=<n> releitura=igual|diferente
volume: sujo=… erro_grave=… FAT#1=igual a FAT#0|DIFERENTE|nao comparado
        perdidos=… cadeias_mas=… ficheiros=… livres_fat=… livres_fsinfo=…
```


---

## 3. O que causava os erros no Windows (histórico)

| # | Defeito | Efeito no Windows 10 |
|---|---|---|
| 1 | `eolite_close_volume()` desmontava NTFS e **depois** chamava `gfat_sync()`/`gfat_unmount()` no objeto FAT errado | estado do volume invalidado; fontes/disco “desapareciam” no Eolita |
| 2 | `EOLITE_SOURCES_MAX` = 8 com RAM + 4 partições SATA | fontes USB nunca listadas |
| 3 | `eolite_goto()` usava `gfat_lookup()` também em NTFS | diretórios NTFS inacessíveis apesar de montarem |
| 4 | Diretório FAT: grupo LFN escrito para lá da entrada `0x00` de fim | ficheiro existia mas só aparecia no Windows depois de chkdsk/scandisk |
| 5 | `gfat_write()` devolvia bytes escritos mesmo com falha de `dirent_update()` | dados órfãos: ficheiro sem tamanho/cluster na entrada |
| 6 | FSInfo (setor 1 e reserva 7) e FAT[1] desatualizados no fim da escrita | Windows pedia “reparar” o volume / chkdsk |
| 7 | Falta de `DIOCFLUSH` antes de fechar | últimos setores perdidos num reset: o ficheiro aparecia e desaparecia |
| 8 | Gravação sem confirmar a unidade de destino | ficheiro/sonda ia para a RAM-disk e nunca aparecia no pendrive |
| 9 | Escrita curta aceite como sucesso | ficheiro truncado e volume inconsistente |
| 10 | Scan USB parava no primeiro `/dev/usb_diskNpN` existente | FAT/NTFS em partição posterior não aparecia no Goto |

---

## 4. Recuperação rápida deste estado

```sh
cd /mnt/c/Users/Windows/Downloads/projetos/girotron-minix
# 1. confirmar os moldes no fonte
grep -n -A14 'static void eolite_close_volume' \
    minix/commands/girotron/girotron_desktop.c
grep -n 'EOLITE_SOURCES_MAX' minix/commands/girotron/girotron_desktop.c
grep -n 'caminho NTFS invalido' minix/commands/girotron/girotron_desktop.c
# 2. testes de host
cc -std=gnu99 -Wall -Wextra -Werror -O1 \
    _tools/tests/girotron_fat_metadata_fault.c -o /tmp/fatfault && /tmp/fatfault
sh _tools/Test-Girotron-Fat32.sh          # termina em FAT32_TESTES_OK
# 3. comparar com a imagem de referencia
python3 _tools/Extract-GiroTron-RamRoot.py \
    _tools/downloads/girotron-15b-uiL-key1-20261201.img /tmp/ref-root.mfs
python3 _tools/Carve-GiroTron-Eolita.py /tmp/ref-root.mfs /tmp/ref-elf
```

Resultados esperados: `FAT_DIRECTORY_BOUNDARIES_VISIBLE`,
`FAT_METADATA_FAILURE_PROPAGATED`, `FAT32_TESTES_OK` e o carve do Eolita com
as mensagens `caminho FAT invalido` e `caminho NTFS invalido`.

> Este documento descreve o estado que funciona na imagem uiL. Não é
> autorização para formatar nada: qualquer reparação de um volume no Windows
> deve ser feita depois de copiar os dados.

## 5. Relato da uiT: fontes tardias e erro de montagem

Na análise do relato de que a imagem `uiT` inicia, mas não monta volumes FAT ou
NTFS, foi encontrado um problema concreto no catálogo: a varredura tinha uma
guarda `done` e só ocorria uma vez. Se os nós de disco ainda não existissem na
primeira chamada, nenhuma abertura posterior do Eolita ou comando `corrigir`
os acrescentava. A varredura agora é idempotente e ocorre também ao atualizar
a listagem com F5. A extração do Eolita da uiT confirmou que essa imagem ainda
contém a mensagem antiga `%s: FAT nem NTFS (%d)`, anterior a esta alteração.

Quando uma fonte não monta, a mensagem agora preserva separadamente os códigos
de erro de FAT e NTFS (`FAT=<n> NTFS=<n>`), em vez de mostrar apenas o último
resultado. Isso permite distinguir fonte indisponível/formato não reconhecido
de falha de leitura.

Esta alteração corrige a janela de descoberta no código, mas não prova por si
só a causa do relato na máquina física. A primeira tentativa de gerar uma
imagem de validação foi descartada porque o construtor alterava
`girotron_usb_experimental` no registro de boot. O wrapper foi então ajustado
para usar `--preserve-boot-config`: preserva `BOOT.CFG` byte a byte e ainda
permite recalcular PVD, MBR, partições e tamanho quando necessário.

A imagem candidata `_tools/downloads/girotron-15b-uiU-eolite-rescan-20261202.img`
foi criada com 185597952 bytes e SHA-256
`6a192ff1f88841b361c3b518860d72947393d2cbfaee13031920c6f1246a4e45`. A
comparação com a uiT confirmou `BOOT.CFG` idêntico (SHA-256
`3c5342c0fc15f64c8d0f126935dca733cb089fe5d5e1fd80558769bf01c7c77f`) e o
build ID permaneceu `20261202-5cab9c81`. O módulo extraído da uiU contém as
mensagens novas de F5 e dos códigos FAT/NTFS, e não contém a mensagem antiga.
A uiT original permaneceu intacta. Ainda falta validar em boot real a
redescoberta com F5 e montar pelo menos um volume FAT e um NTFS; portanto, esta
candidata não confirma ainda a causa nem a correção no hardware.

## 6. Correções subsequentes de seleção USB e do controlador

Na leitura do caminho do companheiro OHCI foi confirmado que a condição
`USBD_POLICY_WHEN_XHCI_EMPTY` estava declarada, mas o laço `auto` não a
verificava: EHCI era iniciado mesmo quando o xHCI já reportava dispositivos.
Agora o `auto` tenta xHCI primeiro, só permite EHCI quando a contagem xHCI é
zero (ou quando xHCI não inicializa), e mantém UHCI/OHCI opt-in. O OHCI
companheiro do EHCI continua protegido por `girotron_usb_legacy=1`, para não
tomar do BIOS a emulação PS/2 sem opt-in.

Também foi corrigido o scan do Eolita: antes o ciclo terminava assim que
encontrava uma única partição USB; agora acrescenta cada nó `p0`–`p3` existente
e só usa `/dev/usb_diskN` se não existir nenhum nó de partição. O limite do
catálogo subiu para 40, suficiente para 16 partições ATA, 16 USB e RAM.
Os testes de contrato foram atualizados para verificar estas duas regras.

A imagem candidata foi construída separadamente:

- `_tools/downloads/girotron-15b-uiV-eolite-usb-policy-20261202.img`
- 185597952 bytes; SHA-256
  `aef3dab1887e9fd7ad4f59879befd280aa8c58a76a202dd7680ac339237c2583`
- Build ID `20261202-5cab9c81`
- `BOOT.CFG` preservado byte a byte da uiU, SHA-256
  `3c5342c0fc15f64c8d0f126935dca733cb089fe5d5e1fd80558769bf01c7c77f`

Validação feita: os 32 testes de contrato passaram; `FAT32_TESTES_OK`;
`NTFS_TESTES_OK` (inclui leitura, escrita e verificação por `ntfs-3g`); e
`Verify-GiroTron-Final-Image.sh` terminou em `VERIFICACAO: OK`, confirmando que
o RAM-root contém os marcadores da política xHCI/EHCI e do Eolita atualizado.
A imagem antiga uiU ficou intacta.

Ainda falta validar em hardware real a enumeração, a navegação no Eolita e a
montagem de volumes FAT e NTFS. Portanto, os testes confirmam as bibliotecas,
o build e a presença do código na imagem, mas não substituem o ensaio no PC.
Não formatar nem reparar volumes de utilizador como parte desse teste.

## 7. Correções após o ensaio da uiV

O utilizador confirmou que a uiV ainda congelava o input e que o Eolita não
montava os discos. A resposta foi restringir o `auto` a xHCI: EHCI, UHCI e OHCI
ficam com a emulação PS/2 do BIOS até existir opt-in explícito por
`girotron_usb_legacy=1` ou seleção forçada do controlador.

O painel Goto agora tem `UP`/`DN` e percorre todas as fontes, em vez de desenhar
e aceitar apenas as primeiras seis. A navegação por `G:` também desloca a lista
para mostrar a fonte encontrada. Se FAT e NTFS falharem ao montar, o refresh
para sem tentar listar o volume desmontado; mantém na barra inferior o
dispositivo e os dois códigos de montagem. A mensagem de instruções de abertura
também deixou de sobrescrever esse diagnóstico.

Os testes de contrato agora verificam a política USB segura, acesso às fontes
depois da primeira página e preservação do erro de montagem. Isso corrige as
causas visíveis no código e torna o próximo teste em hardware diagnosticável;
não prova, por si só, a leitura de um disco físico FAT/NTFS, que depende dos
nós de bloco e dos logs do equipamento.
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