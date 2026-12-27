# AHCI por sysenv, Eolita (icones) e kpack

Escopo historico: este documento registra alteracoes e testes de rondas
anteriores. Disponibilidade AHCI e montagem Eolita FAT/NTFS nao foram
confirmadas na imagem R46. Nao importar binarios antigos para R46; consulte
[limites.md](./limites.md).

Notas das alteracoes desta ronda: icones/bitmaps no explorador Eolita,
copiar/cortar/colar entre unidades (com pastas), interruptor geral do AHCI por
`sysenv` e o resultado da analise do `Eolite.kex` (formato kpack).

## 1. AHCI: interruptor geral e lista de unidades

Ficheiro: `minix/drivers/storage/ahci/ahci.c` (sincronizado pelo
`_tools/Build-GiroTron-15b-UsbDrivers-Image.sh`).

| sysenv | Valores | Efeito |
|---|---|---|
| `ahci` | `1` (omissao) / `0` | `0` = nenhuma unidade AHCI publicada |
| `no_ahci` | `0` (omissao) / `1` | `1` = atalho para desligar |
| `ahci0_map` | lista de portas, ex. `0,2,3` | lista de unidades (ja existia) |
| `ahci0_devices` | igual a `ahci0_map` | nome amigavel, por instancia |
| `ahci_devices` | igual a `ahci0_map` | nome amigavel, global |
| `ahci_verbose` | `0..4` | verbosidade do driver (ja existia) |

Como funciona: com `ahci=0` o driver carrega e inicializa o HBA como sempre,
mas o mapeamento dispositivo->porta fica todo em `NO_PORT`; a partir daí
`ahci_map_minor()` devolve `NULL` e qualquer abertura de dispositivo responde
`ENXIO`. Nao ha `panic` nem espera por discos, e o mesmo binario serve para
arrancar com ou sem disco SATA.

Exemplo no monitor de arranque (linha do menu do GiroTron), para arrancar sem
AHCI: `ahci=0`. Para expor apenas as portas 0 e 2: `ahci0_devices=0,2`.

## 2. Eolita: icones e bitmaps

Ficheiro: `minix/commands/girotron/girotron_desktop.c` (seccao
`Icones (bitmaps)`).

* 18 icones de 12x12 "montados" a partir de primitivas (`fill_rect` e linhas de
  Bresenham): pasta, ficheiro, imagem, arquivo, executavel, disco, pendrive,
  RAM-disk, subir de nivel (`..`), retroceder, avancar, subir, cortar, copiar,
  colar, nova pasta, ver e editar.
* Sem ficheiros de imagem e sem decodificadores: o unico recurso grafico
  continua a ser a fonte 5x7, o que mantem o binario pequeno.
* Onde aparecem: barra de ferramentas (7 botoes), lista Goto (icone por unidade)
  e cada linha da listagem (icone pelo tipo/tal como o Eolite faz).

Barra de ferramentas: retroceder (14..44), avancar (48..78), subir (82..112),
`CT` cortar (120..160), `CP` copiar (164..203), `CL` colar (208..247),
`NP` nova pasta (252..291), `VR` ver (296..335) e `IR` ir para (canto direito).

## 3. Eolita: copiar/cortar/colar entre unidades, com pastas

* O clipboard guarda a origem completa: backend (FAT ou MINIX), dispositivo,
  pasta, cluster e se e pasta ou ficheiro.
* A unidade de origem e aberta numa ligacao propria (`eolite_clip_volume`), sem
  mexer no volume que a janela mostra; serve para FAT->FAT, FAT->MINIX,
  MINIX->FAT e MINIX->MINIX.
* Pastas sao copiadas recursivamente (profundidade maxima 8, 64 entradas por
  pasta) criando a pasta no destino e descendo nela.
* "Cortar" so remove a origem depois de a copia terminar com sucesso.
* `F9`/`F10` (ou `c`/`x`) marcam ficheiro **ou pasta**; `F11` (ou `v`) cola.
* O `..` nunca e copiado.

## 4. kpack (Eolite.kex)

Cabecalho confirmado pela fonte do kpack oficial (`kpack_header.h`):

```
offset 0 : "KPCK"
offset 4 : tamanho descompactado (little-endian)
offset 8 : flags (little-endian; so o 1.o byte conta)
offset 12: fluxo comprimido
  flags[0] = 0x01 -> sem filtro BCJ
  flags[0] = 0x41 -> BCJ x86
  flags[0] = 0x81 -> BCJ2 (nao suportado)
```

O `Eolite.kex` de 2008 declara `unpacked=81516` e `flags=0x41`, ou seja BCJ
x86, mas o payload **nao e LZMA**: testado com `lzma.FORMAT_RAW` para todas as
combinacoes usuais (lc/lp/pb 3/0/2, 0/0/2, 4/0/2, ...) o resultado e sempre
"Corrupt input data". O kpack moderno (KolibriOS-NG, com liblzma) usa o mesmo
cabecalho de 12 bytes; o kpack classico (ate 0.39, o do Eolite de 2008) tinha
algoritmo proprio (LZ77/Huffman). Conclusao: descompactar aquele `.kex` exige o
descompactador classico (`kpack.asm`), nao `xz`/`lzma`.

Ferramenta: `_tools/kpack_unpack.py` (Python 3, so biblioteca padrao) le o
cabecalho, mostra os campos e descompacta os kpack de LZMA+BCJ modernos, com
mensagem explicita quando o ficheiro e do kpack classico.

## 5. Validacao

* `girotron_desktop.c` (Eolita com icones e clipboard entre unidades) compila com
  o compilador do MINIX sem avisos: `-Wall -Wextra -Werror`, codigo de retorno 0;
  o objeto passou de 75276 para 83484 bytes.
* `ahci.c` compila sem avisos com o compilador do MINIX (`-Wall`) e o objeto
  resultante contem a mensagem nova ("desligado por sysenv"), prova de que a
  alteracao entrou no codigo compilado.
* Biblioteca FAT: `_tools/Test-Girotron-Fat32.sh` -> `FAT32_TESTES_OK`.
* Imagem: `_tools/downloads/girotron-15b-fix16-20261122.img`, 185597952 bytes,
  sha256 `d60640bdb1249cc7645cfc9051a115c21c6f4c33f446985e5673b11e0c5dea00`,
  menu 15b confirmado pelo script de build.

## 6. Estado do AHCI na imagem 15b (corrigido)

**Correcao de uma conclusao anterior, que estava errada.** Numa primeira analise
procurei as assinaturas do driver dentro do ficheiro da imagem e conclui que o
AHCI nao estava embarcado:

```
grep -c -a 'HBA v' girotron-15b-fix16-20261122.img   -> 0
```

Esse teste **nao e valido**: o RAM-root vai comprimido (zlib, nivel 1) dentro do
segundo segmento LOAD do modulo `mod06_memory`, pelo que nenhuma mensagem de
nenhum servico aparece em texto simples na imagem. A forma correta de inspecionar
o userland embarcado e extrair primeiro o RAM-root:

```
python3 _tools/Extract-GiroTron-RamRoot.py <imagem> /tmp/root.mfs
grep -c -a 'HBA v' /tmp/root.mfs
```

Feito isso, o driver AHCI **esta la** desde antes (`HBA v` presente). O problema
real era outro e mais fino: o binario embarcado era **antigo**. O build do
RAM-root reconstruia `devmand`, `fb`, `pckbd`, `pci`, `girotron`, `usbd`,
`usb_storage`, `usb_hid`, `mfs`, `libblockdriver` e o servico `memory`, mas
**nunca o `ahci`**: o `destdir.i386/service/ahci` vinha de 8 de Novembro, sem o
interruptor `sysenv`. O `rc` tentava arranca-lo e o driver nao conhecia
`ahci=0` nem `ahci0_devices`.

Correcao aplicada em `Build-GiroTron-RAMRoot-Image.sh`: o driver passa a ser
reconstruido (`bmake -B all install`) e o build tem duas guardas — o binario tem
de existir e tem de conter a mensagem `desligado por sysenv`. Como o RAM-root e
gerado a partir de uma leitura da arvore inteira de `$DESTDIR`, reconstruir o
binario chega para que a versao desta arvore seja a embarcada.

Prova na imagem `girotron-15b-fix17-20261122.img` (RAM-root extraido):

```
grep -c -a 'ahci: desligado por sysenv' /tmp/fix17-root.mfs   -> 1   (binario do driver)
grep -c -a 'desligado por sysenv'       /tmp/fix17-root.mfs   -> 3   (driver + mensagem e comentario do rc)
```

## 7. Interruptor no arranque (`rc`) — e um bug encontrado no caminho

`minix/releasetools/girotron_x86.rc` passou a ter **uma** funcao
`start_ahci_service`, chamada a partir dos dois caminhos que arrancam o
`at_wini`:

* o caminho **USB** (`girotron_hdc_raw_device=auto-usb0`, o que a imagem 15b
  usa por omissao): `at_wini` e iniciado como reserva e a funcao e chamada logo
  a seguir;
* o caminho **IDE** (dispositivo explicito): onde o bloco AHCI ja existia.

A funcao le `/bin/sysenv ahci` e `/bin/sysenv no_ahci`:

* `ahci=0` ou `no_ahci=1` -> `GiroTron: ahci desligado por sysenv` e o servico
  nem e tentado (sem timeouts em maquinas sem SATA);
* caso contrario -> `start_boot_service ahci /service/ahci -dev /dev/c0d0
  -label ahci_0`, como antes;
* qualquer falha devolve 0, para nunca abortar o caminho HDC.

**Bug pre-existente que isto revelou** (e que os testes em QEMU apanharam): o
bloco AHCI vivia apenas no ramo IDE (antigo linha 1491). Como a imagem arranca
com `auto-usb0`, esse ramo nunca corria e o AHCI **nunca era tentado** — o log
serie mostrava `iniciando at_wini: ativo` e a seguir o varrimento de pendrives,
sem uma unica linha de AHCI. Dai a funcao unica: agora o AHCI e tentado nos dois
caminhos, sempre depois do `at_wini` e depois do desktop.

O `rc` continua a correr isto **depois do desktop** (o log mostra
`GiroTron: HDC aguardando desktop`), pelo que nada disto atrasa o arranque
visivel nem o caminho por pendrive.

## 9. Evidencia do teste SATA (QEMU, controlador AHCI emulado)

Corrida `Run-GiroTron-QEMU-Image.py --ahci --data-image <disco 16 MB>` sobre
`girotron-15b-fix20-20261122.img` (a imagem de arranque fica no IDE, o disco de
dados e o SATA). Extracto do log serie, pela ordem em que aconteceu:

```
116: GiroTron: iniciando at_wini
130: GiroTron: iniciando ahci
205: GiroTron: ahci ativo (SATA)
222: GiroTron: scanning USB disks for HDC partition
```

Ou seja: o `at_wini` arranca, o AHCI e tentado a seguir **no caminho USB**
(`auto-usb0`), o driver encontra o controlador e publica o disco (`ahci ativo
(SATA)`) e o varrimento de pendrives continua normalmente — o AHCI nao atrasa
nem bloqueia o caminho USB. O desktop esteve pronto antes de tudo isto, como
sempre (`GiroTron: HDC aguardando desktop`).

Imagens desta ronda: `fix17` (driver novo embarcado), `fix18` (regressao do rc,
descartada), `fix20` (final: driver novo + `start_ahci_service` nos dois
caminhos + guardas de build).

Falta validar em QEMU o desligar (`ahci=0`) com esta mesma receita:

```
python _tools/Set-GiroTron-Boot-Options.py fixes/girotron-15b-fix20.img /tmp/ahci0.img \
    --entry 1 --options ahci=0
python _tools/Run-GiroTron-QEMU-Image.py --image /tmp/ahci0.img --prefix <saida> \
    --data-image _tools/test-results/girotron-sata-blank-16m.img --ahci
```

No log deve aparecer `GiroTron: ahci desligado por sysenv (ahci=0 ...)` e **nenhuma**
linha `iniciando ahci`.

## 10. Ferramentas de teste adicionadas

* `_tools/Set-GiroTron-Boot-Options.py` — acrescenta opcoes de sysenv a uma
  entrada do `BOOT.CFG` (escreve numa copia; ajusta o tamanho no registo de
  diretorio do ISO9660; paga o espaco com as linhas de enchimento do monitor).
* `_tools/Dump-GiroTron-BootConfig.py` — mostra o `BOOT.CFG` de uma imagem
  (foi assim que se descobriu que as opcoes vivem na propria linha `menu=`).
* `Run-GiroTron-QEMU-Image.py --ahci` — poe o disco de dados num controlador
  AHCI emulado (`ich9-ahci`, porta 0), deixando a imagem de arranque no IDE, e
  resume os marcadores de armazenamento (`storage_markers`).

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