# Patch do `girotron_x86.rc` (decidido pelo `sonda.txt` de 2026-11-24)

Estado: **APLICADO** (24-11-2026), depois de ler o `sonda.txt` novo (imagem
`girotron-15b-sonda-20261123.img`). O que se aplicou e **P0** (a causa provada),
mais **P1**, **P4**, **P7** e o rato nao-opcional. **P2** e **P3** continuam
pendentes (nao se verificaram: o `pci` ficou `ativo` em 1 s).

Decisao, pela evidencia do relatorio: `pci` = `ativo`, `usbd.started` ausente,
`devmand-debug.log` vazio, nenhum `/dev/usb_disk*`, `pci.lock` ainda criado e
**todos** os `.expired` com 0 bytes (ou seja: nada morreu por timeout -- o
arranque ficou *preso*). Isto nao e o PCI nem o usbd: e o **diagnostico**.

| O que o `sonda.txt` mostrar | Conclusao | Patch a aplicar |
|---|---|---|
| `REGISTO DE ARRANQUE` com `GiroTron: iniciando PCI: tempo esgotado` (ou `PCI aguardando tempo esgotado`) | O PCI nao subiu em 20 s | **P2** (+ **P3**) |
| `pci` = `indisponivel (PCI USB nao iniciou)` **e** o registo mostra o armazenamento a sair cedo | O worker de armazenamento abortou por nao ver o PCI `ativo` | **P1** + **P2** |
| `pci` = `ativo` e o registo termina em `sem disco USB` / `usbd ... nao confirmado` | O problema esta no usbd/enumeracao, nao no rc | nenhum (ver `devmand-debug.log` no relatorio) |
| `pci` = `ativo`, `usbd.started` presente, sem `/dev/usb_disk*` e `RESIDUOS DE TIMEOUT` com `dd ... timed out` | O `usb_storage` e lento (dezenas de s/operacao) | aliviar os `run_with_timeout 15/10` do varrimento 0xDA (rc:341 e rc:399) |
| Tudo `ativo` e com volume mas o Eolita nao grava | O problema e a escrita (F8/DIOCFLUSH), nao o arranque | nenhum (ja coberto pela seccao ESCRITA) |

## P0 — o diagnostico nunca pode travar o arranque (a causa provada)

Aplicado no topo do `rc`: `boot_status` passou a gravar **primeiro** em
`$boot_log_file` e a mandar o eco por `terminal_echo` (segundo plano, tecto de
400 linhas). O `probe_terminal` decide uma vez, com prazo de 3 s, se o
`/dev/tty00` aceita escrita; se nao aceitar, `girotron_terminal_ok=no` e o
diagnostico fica so no ficheiro. `terminal_copy`/`terminal_dump`/`terminal_ps`
substituem as escritas directas que restavam (o `2>/dev/tty00` dos `dd` passou a
`2>>"$rc_error_log"`). Nao sobrou nenhuma escrita sincrona em `/dev/tty00`: so o
sink, o `exec girotron --desktop` e a variante `--vga-ui`.

## P7 — o rasto do PCI fica no registo

Aplicado em `start_pci_service`: o `exit 0` do `service up /service/pci` nao
prova que o servidor PCI chegou ao fim (`init_complete=0` com `exit=0` no
`sonda.txt`), pelo que o rasto e resumido numa linha do `boot.log`
(`GiroTron: rasto do arranque do PCI (init_complete=...)`) e mostrado a seguir.

## P1 — o worker de armazenamento nao pode escrever em `pci.status` (APLICADO)

Texto final no `rc`:

```sh
            if [ "$pci_current_status" != "ativo" ]; then
                boot_status "GiroTron: HDC aguardando PCI (${pci_current_status:-sem estado})"
            fi
```

## P4 — o armazenamento interno nao depende do PCI (APLICADO)

Os dois `exit 0` que terminavam o worker quando o PCI nao ficava `ativo` foram
removidos: agora regista-se a falha (`USB sem host, a seguir o armazenamento
interno`) e o `at_wini`/`ahci` continuam a ser tentados. O `sonda.txt` mostrou
que `at_wini` e `ahci` funcionam (NFTS/FAT32 no `/dev/c0d0*`), pelo que esta era
a via mais barata para nunca ficar sem volume nenhum.

## P1 — o worker de armazenamento nao pode escrever em `pci.status`

Dois processos escrevem no mesmo ficheiro e apagam-se um ao outro: o worker do
PCI escreve `iniciando`/`ativo`/`tempo esgotado`, e o worker de armazenamento
escrevia `aguardando USB host` por cima. Foi essa escrita que fez a primeira
sonda parecer "coerente" quando o arranque estava a meio.

Ficheiro: `minix/releasetools/girotron_x86.rc` (linhas 1244-1249).

Antes:

```sh
            if [ "$pci_current_status" != "ativo" ]; then
                case "$pci_current_status" in
                indisponivel*|tempo\ esgotado*) ;;
                *) write_component_status pci "aguardando USB host" ;;
                esac
            fi
```

Depois:

```sh
            # O estado do PCI e do worker do PCI (start_pci_service): aqui so se
            # observa. Escrever "aguardando USB host" apagava o "iniciando"/
            # "ativo" dele e fazia uma leitura a meio parecer um estado final.
            if [ "$pci_current_status" != "ativo" ]; then
                boot_status "GiroTron: HDC aguardando PCI ($pci_current_status)"
            fi
```

## P2 — dar tempo ao PCI (e nao confundir "iniciando" com "falhou")

O worker de armazenamento espera 20 s (rc:1320-1333) enquanto o worker do PCI
so arranca o PCI **depois** de o desktop publicar prontidao (ate 120 s, rc:596)
e depois gasta ate 20 s no proprio `service up /service/pci` (rc:244). Ou seja:
o prazo do PCI pode terminar *antes* de o PCI ser tentado; o resultado e
`exit 0` (rc:1346) e o armazenamento morre sem retry para o resto da sessao.

Ficheiro: `minix/releasetools/girotron_x86.rc` (linhas 1320-1333).

Antes:

```sh
            pci_attempt=0
            while [ "$pci_attempt" -lt 20 ]; do
                pci_current_status=
                if [ -r /var/run/girotron-pci.status ]; then
                    pci_current_status=$(/bin/cat \
                        /var/run/girotron-pci.status \
                        2>>"$rc_error_log") || pci_current_status=
                fi
                case "$pci_current_status" in
                ativo|indisponivel*|tempo\ esgotado*) break ;;
                esac
                pci_attempt=$((pci_attempt + 1))
                sleep 1
            done
```

Depois (150 s: 120 s de espera pelo desktop + 20 s do `service up` + folga):

```sh
            pci_attempt=0
            while [ "$pci_attempt" -lt 150 ]; do
                pci_current_status=
                if [ -r /var/run/girotron-pci.status ]; then
                    pci_current_status=$(/bin/cat \
                        /var/run/girotron-pci.status \
                        2>>"$rc_error_log") || pci_current_status=
                fi
                case "$pci_current_status" in
                ativo|indisponivel*|tempo\ esgotado*) break ;;
                esac
                # "iniciando" e "aguardando" sao estados de passagem: o worker
                # do PCI so comeca depois de o desktop estar pronto.
                if [ "$pci_current_status" = "iniciando" ] &&
                        [ "$pci_attempt" -gt 0 ] &&
                        [ $((pci_attempt % 30)) -eq 0 ]; then
                    boot_status "GiroTron: PCI ainda iniciando (${pci_attempt}s)"
                fi
                pci_attempt=$((pci_attempt + 1))
                sleep 1
            done
```

## P3 — falhar o PCI nao pode matar o armazenamento para sempre

Antes: `exit 0` (rc:1346) termina o worker de armazenamento. Depois: tenta de
novo (o lock do PCI ja foi removido pelo `start_pci_service`) e so desiste
depois de algumas voltas, deixando no registo **de quem** e a falha.

Ficheiro: `minix/releasetools/girotron_x86.rc` (linhas 1334-1347).

Antes:

```sh
            if [ "$pci_current_status" != "ativo" ]; then
                case "$pci_current_status" in
                indisponivel*|tempo\ esgotado*)
                    pci_failure=$pci_current_status
                    ;;
                *)
                    pci_failure="PCI USB nao iniciou"
                    write_component_status pci "indisponivel ($pci_failure)"
                    ;;
                esac
                write_component_status hdc "indisponivel ($pci_failure)"
                boot_status "GiroTron: $pci_failure; HDC nao iniciado"
                exit 0
            fi
```

Depois:

```sh
            if [ "$pci_current_status" != "ativo" ]; then
                pci_failure=$pci_current_status
                [ -n "$pci_failure" ] || pci_failure="PCI USB nao iniciou"
                pci_retry=$((pci_retry + 1))
                write_component_status hdc \
                    "indisponivel ($pci_failure); tentativa $pci_retry"
                boot_status "GiroTron: $pci_failure; HDC tentativa $pci_retry"
                if [ "$pci_retry" -lt 3 ]; then
                    # Nova volta ao inicio do bloco do HDC: o lock do PCI ja foi
                    # removido e o arranque USB pode ter falhado so por tempo.
                    sleep 5
                    continue
                fi
                boot_status "GiroTron: desistindo do HDC USB apos $pci_retry \
tentativas sem PCI"
                exit 0
            fi
```

Detalhe a acertar ao aplicar: `pci_retry=0` tem de ser inicializado junto de
`pci_attempt=0`, e o bloco tem de ficar dentro de um ciclo cujo estado inicial
nao dependa do PCI (rever o `while` que ja trata de `usb_startup_status`, por
volta de rc:1270-1319).

## P4 (opcional) — arrancar o disco interno mesmo sem o pendrive

Hoje `start_boot_service at_wini` (rc:1348) e `start_ahci_service` (rc:1360)
vivem **depois** de o PCI ficar `ativo` e dentro do caminho `hdc_usb`. Mover as
duas chamadas para antes da espera pelo PCI (com o proprio timeout) garante
sempre algum armazenamento: se o pendrive falhar, `/dev/c0d*` continua
utilizavel e o Eolita tem volumes. Custo: se o at_wini for lento, atrasa a
cadeia USB -- por isso e opcional e so depois de o novo `sonda.txt` mostrar o
PCI `ativo`.

## Como aplicar e validar

1. Editar `minix/releasetools/girotron_x86.rc` (o ficheiro do projecto: o build
   copia-o para a arvore do MINIX) e correr os testes do contrato:

       py -3 _tools/tests/test_girotron_sonda.py

2. Reconstruir a imagem (o `rc` e um argumento do builder, nao precisa de mais
   nada):

       wsl -d GiroTronUbuntu2204 --exec sh \
           /mnt/c/Users/Windows/Downloads/projetos/girotron-minix/_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
           _tools/downloads/girotron-15b-sonda-p0-20261124.img \
           _tools/downloads/girotron-15b-sonda-20261123.img

3. Verificar a imagem (marcadores da sonda TERMINAL/rato e do diagnostico do rc):

       sh _tools/Verify-GiroTron-Final-Image.sh \
           _tools/downloads/girotron-15b-sonda-p0-20261124.img

4. No hardware, correr `sonda` e ler: a seccao `TERMINAL` (se disser
   `CAIXA CHEIA ... EAGAIN` num dos nos, esta confirmado que era ali que o
   `boot_status` se prendia) e o `REGISTO DE ARRANQUE`, que agora tem de chegar
   a `GiroTron: iniciando PCI: ativo`, `usbd ativo` e
   `GiroTron: HDC using USB storage ...`, alem de `GiroTron Desktop: entrada
   completa: /dev/kbdmux e /dev/mousemux abertos`.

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