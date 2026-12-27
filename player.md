# `player` — o leitor de áudio do GiroTron

Documento do utilitário `/usr/bin/player`, do programa **Player de áudio** do
dock e do **som de abertura** do sistema. Escrito a par do driver HDA
(`som HD.md`): o player é o cliente que usa `/dev/audio` e o `/dev/mixer`.

Estado: **funciona**. Validado no QEMU (perfil HP EliteDesk 705 G1 + Intel HDA):
som de abertura tocado no arranque, janela no dock pela letra **P** (e ALT+P),
barra de progresso a avançar, volume a subir com os botões/setas e a manter-se.

---

## 1. O que é

* **Utilitário**: `player [--once] [--list] [--volume N] [ficheiro|pasta ...]`
  — sem argumentos toca os `.wav` de `/desktop/sons`; com um ficheiro toca-o;
  com uma pasta carrega os `.wav` lá dentro (ordem alfabética) e toca logo.
* **Programa do desktop**: "Player de audio" no catálogo, letra **P** no dock
  (submenu da letra, ao lado do "Persistencia HDC") e atalho **ALT+P**. Tem
  lista de faixas, botões de controlo (`|<`, `PLAY`/`PAUSA`, `STOP`, `>|`),
  barra de progresso com tempos e barra de volume com `-`/`+`.
* **Som de abertura**: `/desktop/sons/girotron-startup.wav` é tocado uma vez
  quando o desktop arranca (ver §4).

---

## 2. Formatos e ficheiros

| Caminho | O que é |
|---|---|
| `/desktop/sons/*.wav` | pasta de sons (aparece no Eolita em "Ambiente de trabalho"; há também o atalho `/sons`) |
| `/var/run/girotron-player.state` | estado publicado pelo player (uma linha) |
| `/var/run/girotron-player.cmd` | **fifo** de comandos (o desktop escreve aqui) |
| `/var/run/girotron-player.request` | comandos deixados quando o player ainda não existia |
| `/var/run/girotron-player.log` | log do player (stdout/stderr), mostrado na janela |
| `/var/run/girotron-som.volume` | **volume partilhado** (`<0-100> <mudo>`), a fonte de verdade |

Formatos de WAV aceites: RIFF/WAVE **PCM** (format 1), 8 ou 16 bits, 1 ou 2
canais, 8000..192000 Hz. Tudo é convertido para PCM 16 bits estéreo antes de ser
escrito em `/dev/audio`.

Linha de estado (campos separados por `|`):

```
estado|indice|total|pos_ms|dur_ms|volume|mudo|faixa
ex.:   tocando|0|1|1420|7510|70|0|/desktop/sons/girotron-startup.wav
```

Comandos aceites no fifo: `play`, `pause`, `stop`, `next`, `prev`, `vol N`,
`mute`, `seek N`, `load <caminho>`, `once <caminho>`, `quit`.

---

## 3. Arquitetura (e porque é assim)

```
desktop (interface)                 player (processo residente)
  le o estado (~200 ms)   <----     /var/run/girotron-player.state
  escreve comandos        ---->     /var/run/girotron-player.cmd (fifo)
  escreve o volume        ---->     /var/run/girotron-som.volume  ---> /dev/mixer
```

* **O desktop nunca abre `/dev/audio`**: só lê um ficheiro da RAM e escreve no
  fifo. Assim o ciclo de desenho nunca pode bloquear em I/O de dispositivo
  (regra do projeto).
* **Um só player residente**: o driver de áudio **não aceita duas aberturas** do
  sub-dispositivo de reprodução (`Sub device 0 is already opened`). Por isso o
  som de abertura, o botão PLAY e o clique numa faixa passam todos pelo **mesmo**
  processo. O som de abertura usa o comando `once <ficheiro>` (toca e fica
  *idle*, sem sair).
* **Pedidos pendentes**: se o player ainda não existir quando o desktop manda um
  comando, o comando fica em `/var/run/girotron-player.request` e o player
  aplica-o ao arrancar (é o que faz o botão PLAY funcionar depois de uma
  reprodução anterior ter terminado).
* **Abrir o canal uma vez**: o `/dev/audio` fica aberto entre faixas (só se
  reabre se a taxa/canais mudarem) e há uma pequena retentativa, porque o fecho
  anterior pode ainda estar a ser processado pelo driver.
* **Volume**: o valor vive em `/var/run/girotron-som.volume`. Quem mexe (botões,
  setas ou console) escreve lá e aplica no `/dev/mixer`; quem lê mostra. O
  estado do player **não** é fonte de verdade para o volume.

---

## 4. Som de abertura

* Ficheiro: `/desktop/sons/girotron-startup.wav` (o WAV viaja na imagem no
  lugar do antigo `/service/sb16`, driver ISA que estas máquinas não têm; o
  `rc.local` move-o para a pasta de sons no arranque).
* Quem o toca: o **desktop**, em `player_startup_sound()` — o `rc.local` não
  pode, porque os processos que ele deixa em segundo plano **morrem** quando o
  `rc` termina.
* Como: pedido `once /desktop/sons/girotron-startup.wav` ao player (o mesmo
  processo que serve o botão PLAY). Só é pedido uma vez e é tolerante à ordem:
  se o WAV ainda não estiver na pasta, tenta de novo a cada 200 ms.
* Som atual: `_tools/sounds/girotron-startup.wav` (7,51 s, estéreo, 44,1 kHz,
  16 bits). `_tools/Make-GiroTron-StartupSound.py` copia-o para a imagem e
  **valida o formato**; sem esse ficheiro, gera um acorde C5-E5-G5-C6 próprio.

---

## 5. Erros encontrados e soluções

### 5.1 `Fragment size does not match user's buffer length`

O `audio_fw` só aceita `write()` do tamanho exato do fragmento. Solução:
`DSPIOMAX` → `DSPIOSIZE` → escrever sempre esse tamanho, completando com
silêncio no fim (o mesmo que o `playwave` oficial do MINIX).

### 5.2 Dois players e `Sub device 0 is already opened`

O som de abertura era um processo `--once` e o botão PLAY lançava outro: o
driver recusava a segunda abertura e o botão parecia morto. Solução: **um só**
player residente + comando `once`.

### 5.3 Processos em segundo plano do `rc.local` morrem

O som de abertura lançado com `&` do `rc.local` era morto quando o `rc`
terminava (o estado ficava "fim:0" = 0 fragmentos tocados). Solução: o som passa
a ser pedido pelo desktop.

### 5.4 Volume "no vai e vem" (não ficava no valor escolhido)

* **Causa 1**: o desktop copiava o volume do **estado do player** (que fica
  atrasado quando o player não está a correr) e revertia o valor a cada leitura.
* **Causa 2**: a janela mostrava esse mesmo valor antigo.
* **Solução**: `/var/run/girotron-som.volume` é a única fonte de verdade; o
  player **republica o estado** quando recebe `vol`/`mute`; o desktop sincroniza
  esse ficheiro (a cada 10 s) em vez de copiar o estado.
* **Verificação**: `_tools/Test-GiroTron-Player-Clicks.py` mede a barra antes e
  depois — `0 → 480` píxeis verdes e **480 → 480** cinco segundos depois.

### 5.5 Teclas engolidas pelo dock

O submenu do dock (letras) tem foco próprio e vem antes do encaminhamento para
as janelas. Solução: com a janela do Player ativa, as teclas de transporte
(setas, espaço, N/P/S) são tratadas **antes** do dock. O resto do teclado ficou
exatamente como estava.

### 5.6 `opendir` no ciclo principal (interface "presa")

A lista de faixas era relida a cada 2 s no ciclo; um `opendir` da RAM-root pode
bloquear e prendia a interface (e os cliques). Solução: a lista é lida quando a
janela do Player abre (ação do utilizador), nunca no ciclo.

---

## 6. Como usar

```sh
# tocar todos os .wav da pasta de sons (em primeiro plano)
/usr/bin/player

# tocar um ficheiro
/usr/bin/player /desktop/sons/girotron-startup.wav

# tocar uma pasta, so uma vez e sair (nao fica residente)
/usr/bin/player --once /desktop/sons

# listar as faixas reconhecidas
/usr/bin/player --list

# mandar um comando a um player que esta a correr
echo "vol 60" > /var/run/girotron-player.cmd
echo "next"   > /var/run/girotron-player.cmd
```

No desktop: **ALT+P** (ou a letra **P** no dock) abre o Player. Teclas com a
janela ativa: **espaço** play/pausa, **setas ←→** volume, **setas ↑↓** escolher
faixa, **N/P** seguinte/anterior, **S** stop.


---

## 7. Testes

`_tools/Test-GiroTron-Player-Clicks.py` — teste **interativo** no QEMU (monitor
por socket de domínio Unix): arranca a máquina, espera pelo desktop, encontra os
três botões da barra de título pela cor, **clica com o rato** e confirma o
resultado pelas capturas; depois abre o Player e mede a barra de volume.

Resultados (imagem `girotron-15b-audio-hda.img`):

| Verificação | Resultado |
|---|---|
| maximizar (verde) | OK — janela passa a ocupar o ecrã (`158,73 -> 64,53`) |
| restaurar (verde) | OK — volta ao tamanho anterior (`64,53 -> 158,73`) |
| fechar (vermelho) | OK — janela desaparece |
| minimizar (amarelo) | OK — janela sai do ecrã |
| volume inicial | 70 % (a barra aparece preenchida a 70 %, e não a 0 %) |
| volume sobe com os cliques | OK — 2 296 → 2 792 píxeis verdes (70 % → 85 %) |
| volume mantém-se (não oscila) | OK — 2 792 depois de 5 s |
| som novo (7,5 s) a tocar | OK — janela mostra `0:01 / 0:07 (14%)` |

Nota do próprio teste: as capturas do `ati-vga` podem devolver o quadro
**anterior** ao clique (atraso de um passo); quando isso acontece, o veredicto
automatizado fica pessimista, mas as imagens guardadas em
`_tools/test-results/` mostram o estado real. A última execução (`clicks8`)
passou as sete verificações de janela e volume; o progresso do som aparece nas
capturas `clicks8-p7.png`, `clicks4-p7.png` e `final2-p3.png`.

Ficheiros de evidência: `test-results/clicks1-p2.png` (o clique nos botões
abria o Eolita — antes da correção), `clicks8-p7.png` (Player a tocar o som de
7,5 s com volume a 70 %) e `clicks8-p4.png` (janela maximizada).

---

## 8. Limitações

* WAV PCM apenas (sem MP3/OGG/FLAC) e sem reamostragem: o ficheiro tem de estar
  numa taxa que o driver aceite (8000..192000 Hz).
* Um só consumidor de `/dev/audio` (limite do `audio_fw`): enquanto o player
  toca, outro programa não consegue abrir o dispositivo.
* A lista de faixas é lida quando a janela abre (não em contínuo): um ficheiro
  novo em `/desktop/sons` aparece ao reabrir o Player.
* `seek` é por comando (não há arrastar da barra de progresso com o rato).
* Sem validação no hardware real: o áudio só pode ser confirmado a ouvir no HP
  EliteDesk 705 G1.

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