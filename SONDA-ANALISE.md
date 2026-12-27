# Análise da `sonda.md` e possíveis resoluções (2026-12-13)

Nota de trabalho a partir da sonda do guest (`Sun Dec 13 18:20:21 2026`),
imagem `girotron-15b-llama2.img`.

## 0. Sonda de 2026-12-17 (HP EliteDesk 705 G1) — o "loop" que atrasava a interface

Duas linhas da sonda bastaram para achar a causa da lentidão:

```
  /var/run/girotron-hdc.log   7677 bytes  ha 0s (17-12-2026 15:29:30)
CONTROLADORES USB (girotron-hdc.log) … USBD-TRACE: OHCI: setup device/endpoint 2/1
                                        USBD-TRACE: OHCI: setup device/endpoint 1/1
                                        USBD-TRACE: OHCI: setup device/endpoint 2/1 …
```

O registo do `usbd` **estava a ser escrito no instante da leitura** e o fim do
ficheiro era sempre a mesma linha, alternando os dois endpoints do teclado e do
rato: `hcd.c` chama `setup_device()` **a cada URB** e cada *poll* de interrupção
do HID (10 ms) escrevia uma linha. O ficheiro (32 KB) enchia e era truncado de
poucos em poucos segundos.

O que **não** era o problema (para não se repetir a caça):

| linha da sonda | leitura correta |
|---|---|
| `HDC:indisponivel`, `DISCO:ausente`, `hdc ausente` | cosmético: o serviço de persistência não arranca no boot (por desenho) |
| `usbd ativo` + `urb stats submits=512 ok=512 err=0` | o USB funcionava; o problema era o **registo** que ele produzia |
| `SOM DRV: ativo: 1002:1308 codec 1002:aa01 …` | o áudio no HP real estava bom (o codec AMD/Realtek foi inicializado) |
| `desktop loop: iter=113 … iter=537 tick50=600` | ~20 iterações/s: o ciclo não estava preso; o **trabalho de fundo** é que o atrasava |

Correção e prova: `PROCEDIMENTO-GERAL` §1 **R10** / §3 **S12** e
`INVENTARIO-SMP-NONPAE-LLAMA2-MENU7.md` **§8.12**. O Gerenciador de Status
passou a ler **uma vez ao abrir + F5**.

## 1. O que a sonda prova (factos)

| Observação | Leitura |
|---|---|
| `EOLITA: ... 64 fontes: 2 MINIX, 62 HD, 0 USB \| 4 montam` | O Eolita **descobre e monta** as partições do HD. O disco **é** acessível. |
| `/dev/c0d0p2  FAT FAT32 OK rotulo='FATX' total=525 MB livres=456 MB` | Existe uma **partição FAT32 montável** no HD (`/dev/c0d0p2`). |
| `/dev/c0d0p0` e `p3` NTFS OK; `p1` NTFS OK | NTFS lê (somente leitura). |
| `/dev/c0d1  open falhou (errno 6 ENXIO)` | O **2.º disco** (onde punha o modelo no teste) **não tem driver** neste arranque. |
| `usb_disk0..3 AUSENTE`; `usbd ativo` | Sem pendrive ligado — normal. |
| `HDC:indisponivel ... WORKER EXIT 239`; `DISCO:ausente` | **Cosmético** (o serviço de persistência não arranca no boot, por desenho). |
| `desktop.ready` presente; `iter`/`rato` a subir | Desktop **funcional** (teclado e rato vivos). |

Conclusão: **o problema do APP_LLM não é o disco** — o HD monta. O APP_LLM
(a) não mostra as unidades porque o parser das listagens só aceita as linhas do
tipo FAT (`<dir>`/`<tamanho>`), e as pastas MINIX saem como **só o nome**;
(b) ocupa o ecrã todo porque é um desenho provisório.

## 2. Possíveis resoluções (por sintoma)

1. **O contentor de UNIDADES não aparece / não lista o RAM-disk**
   - Pôr o `girotron_llm ls` a marcar as entradas MINIX de forma fixa:
     `  <dir>  nome` e `  <file>  nome` (como as do FAT), e o parser do desktop
     aceitar as duas formas.
   - Incluir na lista de unidades o RAM-disk (`/`) e **todos** os nós que o
     Eolita já sabe montar (`/dev/c0d0p0..3`, `/dev/c0d1p0..3`, `/dev/usb_diskN`).
   - Confirmar com a sonda: `/dev/c0d0p2` é a FAT real desta máquina.

2. **Não acho o modelo / "stories15M.bin embutido"**
   - **O modelo NÃO cabe embutido**: o `MOD06_MEMORY` tem ~84,9 MB comprimidos
     e já usa ~77,9 MB; o `stories15M.bin` tem ~58 MB. Só o **tokenizer**
     (0,43 MB) coube (`/usr/bin/tokenizer.bin`, inode 6393).
   - Resoluções possíveis:
     a) **modelo na partição FAT do HD** (`/dev/c0d0p2`, 456 MB livres):
        copiar `stories15M.bin` para lá e o APP_LLM usa-o como padrão;
     b) pendrive (`/dev/usb_disk2`) com o modelo — precisa de USB enumerado;
     c) alargar o módulo de memória (fora do âmbito desta ronda).
   - Ação no código: o padrão do APP_LLM aponta para `stories15M.bin` na FAT;
     o tokenizer é sempre o embutido.

3. **2.º disco para o modelo (`c0d1`)**
   - `c0d1` dá `ENXIO` com `-drive if=ide,index=1` (o `ahci` só reclamou
     `c0d0`), e o molde `ich9-ahci + bus=ahci.0` não deixa esta imagem
     RAM-root arrancar. Alternativa: usar a **FAT do próprio HD** (`c0d0p2`) ou
     o molde USB (`/dev/usb_diskN`).

4. **HDC/DISCO "indisponível/ausente"**
   - Cosmético e por desenho (o `girotron_hdc` não arranca no boot). Nada a
     corrigir para o LLM.

## 3. Encaminhamento

- Corrigir já: layout do APP_LLM (coluna lateral com UNIDADES + FICHEIROS à
  esquerda; CHAT a 70% à direita, com auto-rolagem, entrada de prompt e botão
  Enviar) e o parser das listagens (MINIX + FAT).
- Modelo: `stories15M.bin` por omissão na FAT do HD; tokenizer embutido;
  seleção de outro modelo reconfigura o serviço.---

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