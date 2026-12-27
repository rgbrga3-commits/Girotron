# FAT/NTFS — estado de arte ATUAL (linhagem 15b semPAE, SMP + teclado/rato OK)

> Documento de rastreio criado a 2026-12-13. Fixa **o que está montado agora** no
> Eolita para ler/escrever FAT e ler NTFS a partir de discos IDE/SATA, **como se
> monta** (patches + módulos + drivers) e **tudo o que já deu certo e errado**,
> para o estado de arte não se perder.
>
> Complementa — não substitui — `EOLITA-FAT-NTFS.md` (moldes históricos das
> bibliotecas), `AHCI-E-EOLITA.md` (driver AHCI), `USB-ERROS-E-RESOLUCOES.md`
> (§45/§46/§47, o "porquê" de cada regressão) e `INVENTARIO-LINHA-MONTAGEM.md`
> (hashes de cada imagem).

## 0. Âmbito e identificação

- **Linhagem:** 15b **sem PAE** (entre rondas só muda o `MOD06_MEMORY`),
  **SMP** ativo, **teclado e rato OK** (PS/2 + `kbdmux`/`mousemux`).
- **FAT/NTFS correm DENTRO do Eolita** (`/usr/bin/girotron`), **não** num
  servidor de sistema de ficheiros: a biblioteca fala diretamente com o
  dispositivo de blocos (`/dev/c0d0pN`, `/dev/c0d1pN`, …).
- **Armazenamento:** IDE = `at_wini`; SATA = `ahci` (a ABI foi corrigida — §46).
- **Imagem entregável desta ronda:**
  `_tools/downloads/girotron-15b-eolita-noscan.img`
  sha256 `02c13e9d534c9f014def7b37897a213718382892b8c3294f87f1a63b6b7c017c`
- **Base da linha (entrada, intocada):**
  `_tools/downloads/girotron-15b-ahci-amd.img`
  sha256 `76f40b679e0073a990839c12eb269e914f00cce46bfc79d1e1b3a0568b1cc02a`

> **⚠️ AVX/PAE são OUTRA linha.** Por regra dura do projeto,
> `girotron-pae-v106-v69-avx.img` (v69, com PAE) é linhagem **separada**
> (`pae.md`, `avx.md`). Onde o FAT/NTFS está validado é a **15b semPAE**.
> Nunca misturar `KERNEL`/`BOOT`/`MOD06_MEMORY` das duas linhas; **AVX não entra**
> nesta imagem.

## 1. Componentes do "estado de arte"

| componente | ficheiro no projeto | entra na imagem como | sha256 (fonte) |
|---|---|---|---|
| Biblioteca FAT12/16/32 (R/W) | `minix/commands/girotron/girotron_fat.c` | linkada no `girotron` | `9133e6c1ca828909…` |
| Cabeçalho FAT | `minix/commands/girotron/girotron_fat.h` | (compilação) | `ad3383037c572f93…` |
| Biblioteca NTFS (R/W, fase 6) | `minix/commands/girotron/girotron_ntfs.c` | linkada no `girotron` | `76076c6065eb8c52…` |
| Cabeçalho NTFS | `minix/commands/girotron/girotron_ntfs.h` | (compilação) | `1fdb3c58b5cf8ac2…` |
| Eolita / explorador | `minix/commands/girotron/girotron_desktop.c` | `/usr/bin/girotron` | `3b5b9ec4cc31276f…` |
| Driver SATA | `minix/drivers/storage/ahci/ahci.c` | `/service/ahci` | `4a6a6ec8066b5129…` |
| Script de nós de bloco | `minix/releasetools/girotron-devmadm-block.sh` | `/etc/devmand/scripts/block` | `cb92f3474b0777f4…` |
| Arranque | `minix/releasetools/girotron-15b-rc.local` | `/usr/etc/rc.local` | `10bf8f898e462fd3…` |
| IDE | (base MINIX) `at_wini` | `/service/at_wini` | (base, não se toca) |

**Binários DENTRO da imagem entregável** (é o que interessa no disco):

- `/usr/bin/girotron` = `9c0e103ac0f0ed4273c08ee5ef65fd7dce34de491ec763822ff3fabda0ca9c3b`
- `/etc/devmand/scripts/block` = `cb92f3474b0777f4eed35ba4f99bac2ffbf8be6d2c5c56e26a03787effccdff0`
- `/usr/etc/rc.local` = `10bf8f898e462fd3cdb8f300e54db2d1ba1cf14a97e80d25773656be5d5facd1`
- `/service/ahci` = `3a6417d09e79ce01e7fefbee40e48bde6438d12c2dcced4a22ad22175156d9f3`

## 2. O que as bibliotecas fazem (API)

### 2.1 FAT — `girotron_fat.c` / `.h` (`gfat_*`)
- FAT12/16/32, **leitura e escrita**, setores de 512 B ou maiores.
- Montagem: `gfat_mount(fs, fd, writable, total_sectors)` (0 = ok; <0 = -errno);
  `gfat_unmount`, `gfat_sync`, `gfat_type_name`, `gfat_volume_info`.
- Diretorias: `gfat_dir_open`/`next`/`find`/`count`, `gfat_lookup`.
- Ficheiros: `gfat_read`/`write`/`create`/`remove`/`rename`/`truncate`.
- Manutenção (o `corrigir` do console): `gfat_status`, `gfat_mark_clean`,
  `gfat_repair` (repõe FAT#1, FSInfo, bit "encerrado limpo") e `gfat_format`.
- Convenção: **0 = sucesso; < 0 = -errno** (`EINVAL`, `ENOSPC`, `ENOENT`,
  `EIO`, `EROFS`).

### 2.2 NTFS — `girotron_ntfs.c` / `.h` (`gntfs_*`)
- Fases **1-4 (ler):** deteção/geometria, `$MFT` + fixups + runlists (VCN→LCN),
  `$INDEX_ROOT` (0x90) + `$INDEX_ALLOCATION` (0xA0), ler `$DATA` (0x80)
  residente e non-resident. **Fase 6 (escrever)** só após `gntfs_mount_rw`.
- `gntfs_mount` / `gntfs_mount_rw` / `gntfs_unmount` / `gntfs_type_name`.
- Diretorias: `gntfs_dir_open`/`close`/`next`/`find`/`count`.
- Ficheiros: `gntfs_read`, `gntfs_read_file`, `gntfs_write_file`,
  `gntfs_delete_file`, `gntfs_create_dir`.
- Segurança: recusa `-ENOTSUP` em compressão/sparse/cifra; `gntfs_volume_dirty`,
  `gntfs_mark_clean` (o "ntfsfix" do botão). **Nunca** escreve sem `mount_rw`.

### 2.3 Eolita — escolha do FS (`eolite_open_source`, ~linha 6099)
1. `eolite_device_probe(dev)` **num filho com alarm** — o desktop **nunca** abre
   um nó de dispositivo diretamente. `EOLITE_PROBE_BLOCKED` → "sem resposta do
   driver"; `EOLITE_PROBE_ERROR` → "open erro N" (§33).
2. `open(dev, O_RDWR|O_RDONLY)` com o modo que a sonda provou.
3. **FAT primeiro:** `gfat_mount(...)`. Se falhar, reabre `O_RDONLY` e tenta de novo.
4. **NTFS como recurso:** `gntfs_mount(...)`, sempre só leitura. Falha dupla →
   mensagem `"<dev> FAT=<x> NTFS=<y>"`.
5. Sucesso → `eolite_volume_kind[slot] = EOLITE_VOLUME_FAT|NTFS`; mensagem
   `"FAT32 (escrita)"` ou `"NTFS (F8 para escrita)"`. **F8** pede escrita NTFS
   (`eolite_ntfs_request_write`).

### 2.4 Eolita — descoberta de fontes (`eolite_scan_sources`, ~linha 4274)
- No **processo do desktop** só nascem **RAM-disk** e **Ambiente de trabalho**
  (fontes MINIX). Aqui **não há** `open`/`access`/`opendir` a `/dev` — era isto
  que prendia a interface (§39).
- Quem percorre `/dev` é o **filho da sonda** (`eolite_diag_*`), com `alarm`;
  publica linhas `src|`, `vol|`, `dev|`, `sum|` e o pai junta-as ao Goto.
- `EOLITE_SOURCES_MAX` = **64** (histórico: 8 → 40 → 64).
- Repetição: `EOLITE_DIAG_RETRY` **20 s**, `EOLITE_DIAG_RETRIES` **45×** (~15 min)
  — dá tempo ao `ahci` de subir depois do primeiro `select`.
- **USB só a pedido:** `eolite_diag_scan_usb` (posto a 1 pelo **F5**); os retries
  automáticos **não** varrem USB.

### 2.5 Como o FS chega ao disco (nós de bloco)
- O `devmand` corre `/etc/devmand/scripts/block` (`block up <nome> <major>`) para
  cada disco publicado. O script cria **5 nós** por dispositivo: o disco inteiro
  e `p0..p3` (`DEVSUFFIXES="p0 p1 p2 p3"`), minors 0..4.
- Regra de ouro do script: **remover primeiro uma pasta vazia** com o nome do nó
  (`rmdir`) antes do `mknod` — o RAM-root traz `c0d0p0..` pré-criados como
  **pastas vazias** e o `mknod` falhava com EEXIST ("o Eolita não monta", §38).
- **Só 5 nós**: com 21 nomes antigos (p0..p3 + 16 `pNsM`) o devman ficava **sem
  responder a `/dev`** durante a criação e **matava teclado/rato** (§39).


## 3. Linha de montagem (reproduzir os patches + módulos + drivers)

Pré-requisitos de WSL: distro `GiroTronUbuntu2204`, árvore em `/root/minix-src`,
objetos em `/root/obj.i386`, cross-tools em `/root/obj.i386/tooldir.*`.
Todos os harness vivem em `_tools/`. **A ordem abaixo é a ordem real.**

### Passo A — driver SATA `ahci` (IDE/SATA)
`_tools/Build-GiroTron-AhciDriver.sh` — copia `minix/drivers/storage/ahci/ahci.c`
para `/root/minix-src`, faz `nbmake-i386 -B all install` (com `-Werror`) e deixa
`/root/obj.i386/destdir.i386/service/ahci`. O `at_wini` (IDE) **é o da base**, não
se toca.

### Passo B — Eolita (FAT + NTFS linkados)
1. `_tools/Compile-GiroTron-Eolita.sh` — **verificação**: compila
   `girotron_fat.c`, `girotron_ntfs.c`, `girotron_desktop.c` com `-Wall -Wextra`;
   qualquer aviso na linha do ficheiro falha → tem de terminar em `EOLITA_COMPILA_OK`.
2. `_tools/tmp-build-eolita.sh` — copia `minix/commands/girotron/*.{c,h}` para
   `/root/minix-src/minix/commands/girotron` e faz `nbmake-i386 -B all install`;
   saída `/root/obj.i386/destdir.i386/usr/bin/girotron`.

### Passo C — imagem com o driver + ACL do `system.conf`
`_tools/Make-AhciAmdImage.sh <in> <out>` (por omissão `…-eolita-probe.img` →
`…-ahci-amd.img`): extrai o RAM-root, substitui `service/ahci` (Passo A) e alarga
a ACL `pci class` do serviço no `etc/system.conf` (`Patch-GiroTron-AhciAcl.py`).
Ferramentas: `Patch-GiroTron-MemoryModule.py`, `Patch-GiroTron-RamRootFile.py`.

### Passo D — imagem final do Eolita (a entregável)
`_tools/Make-EolitaNoScanImage.sh <in> <out>` (por omissão
`…-ahci-amd.img` → `…-eolita-noscan.img`). Substitui, por ordem:
1. `usr/bin/girotron` = binário do Passo B;
2. `etc/devmand/scripts/block` = `minix/releasetools/girotron-devmadm-block.sh`;
3. `usr/etc/rc.local` = `minix/releasetools/girotron-15b-rc.local`;
4. `service/ahci` = binário do Passo A (se existir no destdir).
**Guarda de regressão:** o script **falha** se `block` ou `rc.local` tiverem CRLF
(o MINIX responde `sh: .../block: not found` e o Eolita não monta).

### Comando único (esta ronda, dentro do WSL, na raiz do projeto)
```sh
sh _tools/Build-GiroTron-AhciDriver.sh                       # A
sh _tools/Compile-GiroTron-Eolita.sh                         # B (lint)
sh _tools/tmp-build-eolita.sh                                # B (binário)
sh _tools/Make-AhciAmdImage.sh \
    _tools/downloads/girotron-15b-eolita-probe.img \
    _tools/downloads/girotron-15b-ahci-amd.img               # C
sh _tools/Make-EolitaNoScanImage.sh \
    _tools/downloads/girotron-15b-ahci-amd.img \
    _tools/downloads/girotron-15b-eolita-noscan.img          # D
sha256sum _tools/downloads/girotron-15b-eolita-noscan.img   # 02c13e9d…
```

> Nesta ronda a base `…-ahci-amd.img` **já** trazia o driver corrigido
> (`3a6417d0…`), pelo que os Passos A/C são reprodução do histórico; o Passo D é o
> que muda o Eolita, o `block` e o `rc.local`.


## 4. Fluxo de arranque (o que corre, e por que)

Ordem no `rc.local` (só o que toca ao disco):
1. `MAKEDEV c0d0 … c0d1p0 …` — prepara os nós de bloco da base.
2. Serviços: `pci` → `at_wini` (`-dev /dev/c0d0`) → `start_ahci_service`.
3. `start_ahci_service`: lê `sysenv ahci`/`no_ahci`; se `ahci=0`/`no_ahci=1`, não
   tenta (sem timeouts em máquinas sem SATA). Caso contrário arranca
   `ahci -dev /dev/c0d0 -label ahci_0`.
   - **Sucesso** → "ahci ativo (SATA)", "ahci dono do /dev/c0d0; particoes a
     pedido (Eolita)".
   - **Falha** (máquina IDE; `service up` devolve != 0) → o `at_wini`, já de pé,
     fica dono do nó. **Sem qualquer sonda `dd`** (ver §5).
4. **`girotron_hdc` NÃO arranca no boot** → "drivers de disco ativos;
   girotron_hdc nao arranca no boot" (o Eolita lê as partições a pedido).
5. O Eolita arranca; o **filho da sonda** percorre `/dev`, monta o que consegue e
   o pai desenha as linhas `EOLITA:` e `VOLUMES:`.

## 5. O que deu CERTO (validado nesta linha)

### 5.1 No QEMU (perfil HP; disco de dados PS1=FAT32 / PS2=NTFS em `ahci.1`)
Ensaio **`hd3`** — **aprovado**:
- Sonda: `sum|64 fontes: 2 MINIX, 62 HD, 0 USB | 2 montam, 60 sem FAT/NTFS`.
- `src|HD c0d1p0|/dev/c0d1p0` e `src|HD c0d1p1|/dev/c0d1p1`.
- `vol|HD c0d1p0: FAT32 OK` e `vol|HD c0d1p1: NTFS OK`.
- Ecrã: **`EOLITA: 4 FONTES: RAM-DISK / AMBIENTE DE TRABALHO  HD C0D1P0  HD C0D1P1`**
  e **`VOLUMES: HD C0D1P0: FAT32 OK | HD C0D1P1: NTFS OK`**.
- Desktop **vivo**: `iter 400→800`, `TICK50 414→811`, `FRAME 386→388` (relógio a subir).
- **Teclado:** `TAB` moveu o foco do dock (o botão `G` destacou); `F5` re-sondou e
  manteve as 4 fontes.

### 5.2 Provas de biblioteca (host, `_tools/`)
- `Test-Girotron-Fat32.sh` → `FAT32_TESTES_OK` (R/W; `fat_mirror_check.py`, `mkfs.vfat`).
- `Test-Girotron-Ntfs.sh` / `Test-Girotron-Ntfs-Escrita.sh` → `NTFS_TESTES_OK`
  (ler + escrever + verificar por `ntfs-3g`; `Verify-GiroTron-Ntfs-Bank.sh`).
- `Test-GiroTron-Eolita-FatNtfs.py` (E2E no QEMU a percorrer as partições) e
  `Verify-GiroTron-Final-Image.sh` (marcadores dentro do RAM-root).

### 5.3 Outros
- `devmand` + script `block` a criar os 5 nós e a **não** matar o input.
- `EOLITE_SOURCES_MAX` = 64 chega para 16 partições ATA + 16 USB + RAM + desktop.
- `rc.local` com LF (sem CRLF) — a imagem recusa montar se tiver CRLF.


## 6. O que deu ERRADO e a correção (cronologia — NÃO repetir estes erros)

| # | sintoma | causa medida | correção | ref |
|---|---|---|---|---|
| 1 | "HD" aparece como pasta vazia e nunca abre | `/dev/c0d0p0..` pré-criados como **pastas** no RAM-root; `mknod` → EEXIST e `|| exit 1` abortava o upscript | `rmdir` da pasta antes de cada `mknod`; um nó que já é bloco fica | §38 |
| 2 | Teclado/rato mortos com pendrive ligado; relógio parado | script `block` criava **21** nós; o devman ficava sem responder a `/dev` nesse intervalo | `DEVSUFFIXES="p0 p1 p2 p3"` → **5 nós** (disco + p0..p3) | §39 |
| 3 | Interface congela com USB; capturas idênticas | `opendir("/dev")`+`stat` no **ciclo principal** (censo USB e som) com o devman ocupado | censo vai para o **filho da sonda**; desktop lê texto | §39/§40 |
| 4 | USB lento (~50 s/op no OHCI) e desktop parado | varrimento USB no arranque + VFS **servidor único** | `girotron_boot_usb_probe=no`; USB **só no F5** | §40 |
| 5 | Fontes USB nunca apareciam no Goto | lista fixa `usb_disk0..3`, mas os nós reais são `usb_disk2/6/…` | Eolita descobre `/dev` **no filho**; teto de fontes 8→40 | §45 |
| 6 | Discos de HD "desapareciam" do Goto | `EOLITE_SOURCES_MAX 8` enchido por RAM + 4 partições SATA | teto 8→40 (**agora 64**) | EOLITA-FAT-NTFS §2.1 |
| 7 | `OPEN=ENXIO(6)` em todas as linhas HD; sem unidade HD | (a) `at_wini` não serve SATA; (b) sonda `dd` prendia o VFS; (c) `ahci` subia **depois** de a sonda esgotar (3×30 s) | tirar `dd`; arrancar `ahci` direto; retries 20 s×45 | §47 |
| 8 | Boot log parava em `desktop loop: iter=105` | sondas `dd /dev/c0d0p0` via `at_wini` (SATA) prendem o **VFS** | `start_ahci_service` **sem** `dd`; `at_wini` só de reserva | §47 |
| 9 | Congelava ~3 s depois de arrancar | `girotron_hdc` abria `/dev/c0d0` R/W e prendia o VFS | `girotron_hdc` **fora do boot** ("só drivers") | §47 |
| 10 | `ahci` nunca era tentado | o bloco AHCI vivia só no ramo **IDE**; a imagem arranca `auto-usb0` | `start_ahci_service` **única**, chamada nos dois caminhos | AHCI-E-EOLITA §8 |
| 11 | `port_hardreset` nunca retornava (init preso) | `micro_delay(1000)` dependia da 1.ª calibração do TSC | espera COMRESET por **contagem de leituras MMIO** | §46 |
| 12 | Ler o MBR dava `EINVAL`; `part[1..]` a zeros | ABI: árvore de build **PAE** (vumap 16 B) vs kernel **não-PAE** (8 B) | `setup_prdt` lê `SYS_VUMAP` em `{u32 a; u32 s}` e copia | §46 |
| 13 | Sonda dizia "0 USB" e o disco novo só aparecia minutos depois | `usb_disk6` publicado **depois** da 1.ª medição | retries (`RETRY 20 s × 45`) + `F5` com `eolite_diag_scan_usb` | §47 |
| 14 | `sh: /etc/devmand/scripts/block: not found` | `block`/`rc.local` com **CRLF** | manter **LF**; a `Make-EolitaNoScanImage.sh` recusa CRLF | §38 |

> Ligação aos documentos: **§38/§39/§40/§45 = `USB-ERROS-E-RESOLUCOES.md`**;
> **§8 = `AHCI-E-EOLITA.md`**; **§46/§47 = `USB-ERROS-E-RESOLUCOES.md`**;
> moldes das bibliotecas = `EOLITA-FAT-NTFS.md`.


## 7. Como testar (QEMU no WSL)

### 7.1 Construir o disco de dados (PS1 FAT32 + PS2 NTFS)
```sh
wsl -d GiroTronUbuntu2204 -e bash <proj>/_tools/Make-GiroTron-Data-Disks.sh
# -> /tmp/girotron-hd-ps1ps2.img : MBR, 2 particoes primarias (PS1=FAT32, PS2=NTFS)
```
No QEMU entra como **index=1** → o Eolita vê `/dev/c0d1p1` (FAT32) e
`/dev/c0d1p2` (NTFS) — exatamente o caso do HP. Ferramentas: `mkfs.vfat`+`mmd`/
`mcopy` (mtools) e `mkntfs`+`ntfscp`/`ntfs-3g`.

### 7.2 Ensaios de arranque (janela visível, perfil HP)
- `_tools/Run-GiroTron-WSL-Boot-Test-HD.sh`, `Run-GiroTron-Eolita-Hd-Test.sh` e
  `Test-GiroTron-Eolita-FatNtfs.py` (E2E a percorrer as partições).
- `--display sdl` (janela visível) e `-name "Computador: HP EliteDesk 705 G1,
  BIOS de 2014 e Radeon R7"` (**vírgulas dobradas** — uma vírgula separa opções).
- Disco de dados em `ich9-ahci` porta 1; capturas por `screendump` no monitor QMP.

### 7.3 Marcadores que APROVAM
- `ahci ativo (SATA)` e `ahci dono do /dev/c0d0; particoes a pedido (Eolita)`;
- `EOLITA: 4 FONTES: … HD C0D1P0  HD C0D1P1`;
- `VOLUMES: HD C0D1P0: FAT32 OK | HD C0D1P1: NTFS OK`;
- `sum|64 fontes: 2 MINIX, 62 HD, 0 USB | 2 montam`;
- relógio e `iter` a subir; `TAB` muda o foco do dock; `F5` re-sonda.

### 7.4 Critérios de FALHA (regra dura do projeto)
- Tela escura **1 min** após ativar o VBE → abortar e dar FALHA.
- Relógio da barra parado **>2 s** → FALHA (desktop travado).
- Tecla **sem** mudança visível na interface → FALHA.

### 7.5 Avisos de ambiente
- QEMU **não** emula o BIOS HP de 2014, o FCH AMD nem a Radeon R7 — registar no
  resultado (o AHCI aqui é o `ich9-ahci`).
- No WSL, processos em *background* morrem quando a sessão fecha: usar
  `setsid nohup` e sondar os logs.

## 8. Regras de ouro e zonas sensíveis (para não perder o estado de arte)

- **Nunca** pôr `open`/`access`/`opendir`/`stat` de `/dev` (nem I/O potencialmente
  bloqueante) no processo do desktop, no `handle_key`/`handle_mouse` ou no ciclo
  `select`: vai para o **filho da sonda** com `alarm`.
- **Nunca** pôr `dd`/sondas bloqueantes no arranque — prendem o VFS (servidor único).
- **`girotron_hdc` fora do boot.**
- Manter `block` e `rc.local` em **LF**.
- A linhagem é **15b semPAE**; **não** misturar com a linha PAE/AVX (v69).
- Só `MOD06_MEMORY` muda entre rondas; `BOOT`/`KERNEL` são os da base.
- Ao corrigir um bug, **reverter primeiro** o que se mudou fora do pedido.

### Limites e pendências
- **Ensaio no HP real pendente** (esperado: BIOS em AHCI → `ahci ativo (SATA)` →
  FAT/NTFS no Eolita; BIOS em IDE → `at_wini` dono do nó).
- Rodapé `HDC: INDISPONIVEL (WORKER EXIT 239) | DISCO: AUSENTE` é **cosmético**
  (o serviço de persistência não arranca no boot, por desenho); as unidades HD
  montam e abrem.
- NTFS é **leitura por omissão**; escrita só com `F8` e recusa
  compressão/sparse/cifra.
- `at_wini` (IDE) usa os binários da **base**; não há driver IDE novo nesta linha.

---

*Documento criado a 2026-12-13. Se algum hash de fonte mudar, atualizar a secção 1
e a linha correspondente em `INVENTARIO-LINHA-MONTAGEM.md`.*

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