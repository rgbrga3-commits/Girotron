# Plano de integração do LLM no GiroTron

## O que foi confirmado pelo agente (evidência real)

| Item | Resultado |
|---|---|
| `run.c` (llama2.c) compila para i386 MINIX com `-std=gnu99` | Sim (compilação para objeto verificada) |
| GCC 4.5.4 aceita C++17 | Não. Máximo: `-std=c++0x` (C++11 parcial) |
| `mmap` existe na libc MINIX | Sim; mapeamento de arquivo grande: não testado |
| pthreads paralelas | Não. `libmthread` é cooperativa |
| `llama.cpp` completo viável | Não (C++17, threads) |
| `llama2.c` viável | Sim, C99 puro, serial |

## Arquitetura

```
[Desktop GiroTron]
   janela Chat
       |  IPC (FIFO /var/run/girotron-llm-req/resp)
       v
[girotron_llm_service]  processo de usuário MINIX
   |
   |-- girotron_hdc_context (3 níveis: working/episodic/semantic)
   |       consulta HDC antes de cada geração
   |       aprende cada troca no nível working
   |
   |-- run.c (llama2.c, C99, serial)
   |       temperatura e top-p controlados por gravity
   |       desrupção: ajuste dinâmico por entropia da distribuição
   |
   `-- girotron_llm_sampler (gravity/spin sem pthreads)
```

## Dinâmica gravity/spin: implementação real

| Conceito | Implementação |
|---|---|
| gravity=1 (Yin/contenção) | temperature=0.1, top-p=0.5 |
| gravity=0 (Yang/exploração) | temperature=1.5, top-p=1.0 |
| Desrupção controlada | Se entropia > limiar: gravity cai temporariamente |
| Restauração | Se entropia < 70% do limiar: gravity volta ao valor original |

Não há multiplicações de matrizes especiais nem rotações de fase
implementadas nesta camada. Essas operações já existem dentro do
`run.c` (atenção multi-cabeça, embeddings RoPE). O `gravity` só
controla a amostragem, que é onde o controle de exploração/contenção
realmente importa para a qualidade das respostas.

## Cluster Master-Slave: o que é realista agora

O MINIX tem TCP/IP funcional. Um protocolo de cluster mínimo:

1. Master envia `girotron_llm_request_t` por TCP para cada slave.
2. Slave executa inferência de uma camada (layer sharding) e devolve
   os ativações intermediárias.
3. Master agrega e continua.

**Problema**: o `run.c` não tem API para executar só algumas camadas.
Isso exige modificar o `forward()` para aceitar `layer_start` e
`layer_end`. É factível mas representa 1-2 semanas de trabalho após
a integração básica funcionar.

**Recomendação**: rodar tudo no nó único primeiro. Cluster depois.

## Fases de implementação

### Fase 0 (já confirmado pelo agente): 1-2 dias
- Baixar TinyStories 15M (~60 MB) e tokenizer do llama2.c
- Compilar `run.c` com `-std=gnu99` no MINIX
- Medir tokens/s no QEMU
- Critério: > 1 token/s com modelo 15M (qualquer velocidade é suficiente
  para o protótipo; a qualidade do texto virá com modelos maiores)

### Fase 1: integração básica - 1 semana
- `girotron_llm_service.c` como processo de usuário
- FIFO para IPC com o desktop
- Janela Chat no desktop (campo de texto + área de resposta)
- HDC working level conectado

### Fase 2: gravity dinâmico - 3 dias
- Ajuste de temperature/top-p por gravity
- Desrupção por entropia
- Slider "Gravidade" na janela Chat (0=explorar, 1=conter)

### Fase 3: HDC em três níveis - 1 semana
- Episodic: salvo entre sessões no disco IDE (já funciona)
- Semantic: só com confirmação do usuário
- Consulta combinada antes de cada geração

### Fase 4: modelos maiores - depende da memória disponível
- 1B Q4 (~550 MB): viável com mmap se funcionar no MINIX
- 3B Q4 (~1,8 GB): exige leitor por blocos
- 7B: não cabe no i386

## Checklist de testes

- [ ] Fase 0: `run.c` gera texto no QEMU (qualquer texto coerente)
- [ ] Fase 1: janela Chat envia prompt e recebe resposta
- [ ] Fase 2: gravity=0 gera texto mais variado que gravity=1
- [ ] Fase 3: prompt relacionado a troca anterior recupera contexto HDC
- [ ] Sem mmap: se mmap falhar para modelo grande, leitor por blocos
      funciona sem corromper os pesos

## Notas sobre o llama2.c

O `run.c` tem um `main()`. Para integrar como biblioteca:
- Opção A: renomear `main` para `llm_main_unused` com sed antes de compilar.
- Opção B: compilar com `-DGIROTRON_LLM_SERVICE` e adicionar no topo do run.c:
  ```c
  #ifdef GIROTRON_LLM_SERVICE
  #define main llm_main_unused
  #endif
  ```
- O agente deve escolher A ou B e documentar.

O `Sampler` do `run.c` tem campos `temperature` e `topp` que podem ser
alterados diretamente antes de cada chamada a `sample()`. O código do
serviço faz isso após cada atualização do estado de desrupção.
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