# MINIXAI — motor Mamba/SSM e cluster Master/Slave sobre TCP puro

Subsistema novo, integrado na árvore do GiroTron MINIX 15b. Acrescenta, sem
alterar o comportamento por omissão do arranque:

* um motor **Mamba / State Space Model linear**, com complexidade $O(N)$ e
  zero matrizes de atenção $O(N^2)$;
* um **daemon de rede binário** (`ai_netd`) que liga um **Master** a vários
  **Slaves** por TCP puro (RJ45), com escrita directa nas arenas por
  `dst_offset` (sem `malloc` por pacote);
* **treino distribuído** com *data parallelism* e *ring all-reduce* sobre os
  gradientes;
* uma ferramenta de prova (`minixai`) que valida o motor **no próprio MINIX**.

Regras do `PROCEDIMENTO-GERAL.md` respeitadas: R1 (diagnóstico em ficheiro
próprio), R2 (terminal é eco, nunca requisito) e R3 (nada bloqueia).

---

## 1. Mapa de ficheiros

| Ficheiro | Papel |
|---|---|
| `minix/include/minix/minixai.h` | ABI comum: cabeçalho de fio, ids de tensor, sub-funções `SYS_AI`, descritor de arena |
| `minix/lib/libminixai/kernels.inc` | corpo dos kernels, incluído **duas vezes** (escalar e AVX) |
| `minix/lib/libminixai/kernels_scalar.c` | instância ANSI C (`*_scalar`) — o fallback sempre disponível |
| `minix/lib/libminixai/kernels_avx.c` | instância compilada com `-mavx -mfma` (`*_avx`) |
| `minix/lib/libminixai/dispatch.c` | gate CPUID/XGETBV + símbolos públicos |
| `minix/lib/libminixai/model.c` | passo SSM, retropropagação, SGD, serialização |
| `minix/lib/libminixai/mamba.h` | API do motor |
| `minix/lib/libminixai/Makefile.inc` | peças comuns aos dois consumidores |
| `minix/servers/minixai/main.c` | `ai_netd`: Master, Slave, protocolo, arena |
| `minix/servers/minixai/Makefile` | instala `/service/ai_netd` |
| `minix/usr.bin/minixai/minixai.c` | `minixai simd\|selftest\|bench\|train\|kernel-test` |
| `minix/usr.bin/minixai/Makefile` | instala `/usr/bin/minixai` |
| `minix/usr.bin/minixai/minixai_exit.c` | saída normal do processo filho no teste AVX |
| `_tools/minixai_selftest.c` | prova numérica completa (host) |
| `_tools/minixai_probe.c` | sonda de gradientes parâmetro a parâmetro (host) |

Integração no build: `_tools/Build-GiroTron-15b-UsbDrivers-Image.sh`
(sincroniza os ficheiros) e `Build-GiroTron-RAMRoot-Image.sh` (compila e
coloca os binários na raiz de memória).

---

## 2. O modelo

Um bloco selectivo:

```
xz   = W_in · u                    # [2·dm]: z | x
x_c  = conv1d_causal(x, conv_w, conv_b)   # depthwise, kernel dc
Δ_c  = softplus(dt_w · x_c + dt_b)        # selectivo, full-rank
B_s  = b_w · x_c ;  C_s = c_w · x_c       # selectivos
h_cs = exp(A_cs·Δ_c)·h_cs + Δ_c·B_s·x_c   # A = -exp(a_log)
y_c  = Σ_s C_s·h_cs + D_c·x_c
out  = W_out · (y ⊙ silu(z))
```

* `h` tem `d_model × d_state` floats; o custo por passo é
  $O(d_{model}\cdot d_{state})$ — **linear em N**, sem atenção.
* As projecções de `Δ`, `B` e `C` são **full-rank** (dependem de `x_c`). Foi
  uma decisão deliberada: a projecção de baixo rank (`dt_rank`) do Mamba
  original parte um mesmo vector por vários canais e isso tornou a
  retropropagação difícil de verificar; com full-rank cada gradiente é local
  e foi validado por diferenças finitas.
* `minixai_mamba_backward()` é um **BPTT truncado a 1 passo**: o estado
  anterior é tratado como constante (documentado e testado assim).
* `minixai_mamba_export_weights/import_weights` e
  `export_grads/import_grads` usam uma **ordem canónica** (a ordem dos campos),
  igual em todos os nós — é isso que permite fatiar o modelo em blocos.

---

## 2b. Pesos ternários `{-1, 0, +1}`: substituir multiplicações por somas

Onde o formato do tensor o permite, o laço interno deixa de multiplicar.

```c
/* y[i] = (Σ_{w=+1} x[j]  −  Σ_{w=−1} x[j]) · gamma[i] */
void minixai_gemv_ternary(float *y, const int8_t *w, const float *gamma,
                          const float *x, int m, int n);
```

Uma só implementação (`kernels.inc`), duas instâncias (`_scalar`, `_avx`).
Dentro do laço há **apenas somas** (`pos += …`, `neg += …`) e uma selecção de
sinal; a **única** multiplicação é a desquantização, uma por linha
(`O(m)`, não `O(m·n)`). Com `gamma` potência de dois pode trocar-se por
`ldexpf` e ficar com **zero** multiplicações.

Quantização (absmean, BitNet b1.58) por linha:

```
gamma_i = mean(|W_i|)          w_t = clamp(round(W_i / gamma_i), −1, +1)
```

### Política: por tensor, e diferente em treino e inferência

| Fase | O que faz | Porquê |
|---|---|---|
| **Inferência** | `minixai_mamba_set_quant_mode(m, MINIXAI_QUANT_TERNARY)`: `in_w` e `out_w` passam por `gemv_ternary` | são as duas projecções densas; é aí que as multiplicações pesam |
| **Treino** | o *backward* e o `SGD` **continuam em FP32** (STE): os buffers quantizados só servem o *forward* e são reconstruídos com `minixai_mamba_requantize()` depois de cada `SGD` | substituir multiplicações no *backward* com gradientes pequenos faz oscilar ou divergir |

Não é aplicado a tudo: `a_log`, `d_param`, `conv_w/conv_b`, `dt_*`, `b_w`,
`c_w` e o estado `h` permanecem em FP32 — são exactamente as grandezas
sensíveis (decaimento, portas selectivas, recorrência) que perderiam
qualidade.

O modo viaja no protocolo, no campo `quant_mode` do cabeçalho, por bloco; o
receptor compara com o seu próprio modo e regista a divergência
(`ai_netd: bloco em modo X, no em modo Y`). A decisão é do modelo, não do
kernel do MINIX — o microkernel não tem uma linha de aritmética de IA.

### Evidência

| Prova | Resultado |
|---|---|
| Pesos ternários ficam em `{-1,0,+1}` | verificado em `_tools/minixai_selftest.c` |
| Erro relativo do GEMV ternário vs denso | `2.85e-02` (≈2.8 %, o esperado para b1.58) |
| O modo muda mesmo o *forward* | `_tools/minixai_mode_diff.c`: diferença total `1.97e-02` entre FP32 e ternário |
| Cluster com `--quant ternary` | 30 rondas, master e slave com o mesmo checksum |
| Restantes 10 famílias de gradientes | continuam a passar (o ternário não toca no *backward*) |

> Nota honesta: no MINIX o kernel não emite `ymm` (ver §5.1), por isso as
> somas vectorizam em SSE. O ganho algorítmico — **zero multiplicações no
> laço** — é independente do vectorizador e mantém-se.

---

## 3. Protocolo de fio

Cabeçalho de 42 bytes, empacotado com `__attribute__((packed))` (o GCC 4.5.4
do MINIX não suporta `#pragma pack(push,…)`):

```c
uint32 magic;      /* 'MXAI' = 0x4D584149 */
uint16 version;    /* 1 */
uint16 type;       /* MSG_* */
uint16 flags;      /* LAST, ... */
uint16 tensor_id;
uint32 seq;
uint64 dst_offset; /* deslocamento na arena do RECEPTOR */
uint64 payload_len;
uint64 arg;
```

Mensagens: `HELLO(0)`, `HELLO_ACK(1)`, `WEIGHTS_CHUNK(2)`, `STATE_SYNC(3)`,
`GRAD_CHUNK(4)`, `BARRIER(5)`, `DONE(6)`, `QUIT(7)`.

Um tensor é enviado em blocos de **16 KiB**; o último leva `MINIXAI_FLAG_LAST`.
O receptor escreve **directamente** em `arena + dst_offset` — não há
`malloc`/`free` por pacote nem parsing textual.

Ronda do Master:

1. exporta os pesos para a arena e envia-os a todos os Slaves;
2. envia `BARRIER`;
3. treina no seu próprio shard (rank 0);
4. recebe os gradientes de cada Slave (`GRAD_CHUNK` + `DONE` com a perda);
5. soma, divide por `nós` (`allreduce_average`) e aplica `SGD`;
6. repete.

Slave: recebe pesos → treina → exporta gradientes → envia → espera o próximo
`BARRIER` ou `QUIT`.

---

## 4. Como construir e correr

### 4.1 Prova no host (rápida, sem imagem)

```sh
cd minix/lib/libminixai
gcc -std=c99 -O2 -I. -o /tmp/minixai_selftest \
    ../../../_tools/minixai_selftest.c \
    kernels_scalar.c kernels_avx.c dispatch.c model.c -lm
/tmp/minixai_selftest              # avx+fma
MINIXAI_FORCE_SCALAR=1 /tmp/minixai_selftest   # ANSI C
```

### 4.2 Cluster Master/Slave no host (TCP real)

```sh
gcc -std=gnu99 -O2 -Iminix/include -Iminix/lib/libminixai \
    -o /tmp/ai_netd minix/servers/minixai/main.c \
    minix/lib/libminixai/{kernels_scalar,kernels_avx,dispatch,model}.c -lm

# terminal 1
/tmp/ai_netd --role master --port 8341 --nodes 2 --rounds 40

# terminal 2
/tmp/ai_netd --role slave --master 127.0.0.1 --port 8341 --rounds 40
```

Os dois nós terminam com o **mesmo checksum de pesos** — é a prova de que o
all-reduce fecha.

### 4.3 Imagem MINIX

```sh
GIROTRON_IMGRD_COMPRESSED=1 ./_tools/Build-GiroTron-15b-UsbDrivers-Image.sh \
    _tools/downloads/girotron-15b-minixai-<data>.img \
    _tools/test-results/girotron-15b-restauracao-base-20261118.img
```

A imagem passa a conter `/service/ai_netd` e `/usr/bin/minixai`.

### 4.4 Ligar o cluster no arranque (opt-in por sysenv)

No `BOOT.CFG`, na entrada de menu pretendida:

```
girotron_ai_role=master  girotron_ai_nodes=2  girotron_ai_rounds=200
girotron_ai_port=8341
```

No Slave: `girotron_ai_role=slave girotron_ai_master=10.0.0.1`.

Sem `girotron_ai_role`, tanto o selftest do `rc` como o daemon de rede
permanecem desligados. Com `master` ou `slave` explícito, o `rc`:

1. regista `GiroTron: minixai role=... porta=...`;
2. corre `minixai selftest` com prazo de 60 s e regista `minixai selftest OK`
   (ou a falha) — o log completo fica em `/var/run/girotron-ai-selftest.log`;
3. deixa o lançamento de `/service/ai_netd` para
   `/etc/girotron-netinit`, que só o inicia depois de obter um endereço IP.
   O log fica em `/var/run/girotron-ai-netd.log`.

Assim, sem configuração explícita, o arranque não executa o selftest nem
inicia o daemon.

### 4.5 Ficheiros de diagnóstico (R1)

| Ficheiro | Conteúdo |
|---|---|
| `/var/run/girotron-ai-netd.log` | timeline do daemon (ligações, rondas, perdas) |
| `/var/run/girotron-ai-netd.status` | `role`, `round`, `loss`, `peers`, `simd` |
| `/var/run/girotron-ai-arena` | descritor da arena (`base`, `bytes`, `port`) |
| `/var/run/girotron-ai-selftest.log` | saída do `minixai selftest` no arranque |

---

## 5. Estado de validação e limitações

O estado da imagem atual e sua linhagem têm fonte única em
[limites.md](./limites.md). As imagens descritas nos registos mais antigos
abaixo não são a base vigente.

### Provas da R46

| Prova | Resultado |
|---|---|
| Desktop no QEMU | primeiro frame visível; captura `girotron-v13-r46-haswell.png` |
| SMP e `SYS_AI` | `SYS_AI_KERNEL_TEST: PASS`; quatro CPUs e migrações testadas |
| Janelas físicas | incluídas no teste composto aprovado, dentro do limite físico atual; sem validação acima de 4 GiB |
| AVX | não aprovado: auditoria encontrou seis comparações YMM corretas e filho `waitpid` com saída 0, mas o comando externo terminou com status 240 |
| Identidade da imagem | R46: 185597952 bytes; SHA-256 `1222012cbbf2554ba9bdb11517e4f97b43f4e4208ffdbfa9f3bcaaf10da53332` |

Auditoria AVX derivada da R46:
[`girotron-v13-r46-avx-exit-audit-v4-20261204.serial.log`](./_tools/test-results/girotron-v13-r46-avx-exit-audit-v4-20261204.serial.log).
O status `240` é o retorno do processo externo recebido por `run_with_timeout`,
não o status do filho (0); veja [limites.md](./limites.md) para a análise e a
causa ainda não confirmada. O log anterior
[`girotron-v13-r46-quick-verify.serial.log`](./_tools/test-results/girotron-v13-r46-quick-verify.serial.log)
não deve ser usado como prova de aprovação AVX: aceitava o status 240 com base
somente na mensagem de preservação.

### Evidências históricas do subsistema (não são validação da imagem R46)

Os seguintes resultados de host pertencem às rondas anteriores e não provam
que esses mesmos binários estejam empacotados na R46:

| Prova histórica | Resultado registrado |
|---|---|
| Motor e serialização | determinismo, treino e diferenças finitas de dez famílias de gradientes passaram |
| Cluster TCP Master/Slave | 40 rondas e checksum final igual (`6c08872be66f6083`) |
| ASan | sem overflow ou fuga nas versões testadas do daemon e do motor |
| Imagem v38 | evidências antigas estão em `_tools/test-results/girotron-v38-*`; v38 não é base vigente |

### Limitações que permanecem

1. **PAE e RAM acima de 4 GiB não estão implementados.** `phys_bytes` no i386,
   as tabelas do kernel/VM e a inicialização de paginação ainda são de 32 bits;
   o mapa é limitado abaixo de 4 GiB. Não basta ativar `CR4.PAE` ou mudar o
   resultado de `AI_QUERY`. Detalhes e consequências estão em
   [limites.md](./limites.md).
2. **As janelas físicas não cobrem endereços acima de 4 GiB.** O teste R46
   valida as operações dentro da faixa atual; não valida a futura migração PAE
   nem substitui testes de ownership, repetição e erro depois dessa migração.
3. **O status de saída do teste AVX é 240.** A R46 emite a mensagem completa
   de sucesso e o teste só aceita o caso quando ela aparece; ainda é necessário
   explicar a anomalia e confirmar o encerramento do filho por uma prova
   independente.
4. **FAT/NTFS, AHCI e input USB em hardware não foram validados na R46.** Testes
   de host e resultados de uiT/uiU/uiV não provam montagem ou operação física
   nessa imagem.
5. **`ai_netd` depende de rede configurada manualmente.** A política do projeto
   mantém `inet` sem arranque automático; `dt_rank` continua aceite mas
   ignorado, conforme §2.

### Testes opt-in de inferência local

O binário `/usr/bin/minixai` inclui probes que não são executados durante o
arranque:

```sh
minixai local-inference-test threads
minixai local-inference-test mmap-large /caminho/para/checkpoint.bin
minixai local-inference-test physical-memory
```

`threads` confirma criação, execução, yield e join por meio da compatibilidade
pthread do `libmthread`; o resultado identifica explicitamente o escalonador
cooperativo e não representa paralelismo SMP. `mmap-large` exige um arquivo
maior que 2 GiB e mapeia/desmapeia janelas de 16 MiB, verificando bytes no
início e no fim de cada janela sem mapear o arquivo inteiro nem criar um
fixture gigante. `physical-memory` consulta `_SC_PHYS_PAGES` e só retorna
sucesso se o MINIX reportar mais de 4 GiB; `LIMIT` significa que o teste
executou, mas o sistema não expôs esse volume de RAM.

Para compilar o `run.c` upstream com o cross-compiler MINIX:

```sh
sh _tools/tests/test_llama2_c_minix_compile.sh \
    /caminho/para/llama2.c /caminho/para/i586-elf32-minix-gcc \
    /caminho/para/destdir.i386
```

Depois de instalar um binário MINIX `run`, um checkpoint e tokenizer
compatíveis, o teste de inferência real é:

```sh
sh _tools/tests/test_llama2_c_minix_runtime.sh \
    /usr/bin/run /caminho/para/checkpoint.bin \
    /caminho/para/tokenizer.bin 2
```

O teste de configuração QEMU com 6144 MiB verifica apenas que o runner passa
`-m 6144M`; a confirmação de RAM reconhecida pelo guest exige executar
`physical-memory` dentro da VM ou do hardware. Os probes ainda precisam ser
compilados e executados na imagem MINIX para obter resultados de runtime.

---

## 6. Próximos passos, por ordem de valor

1. Migrar conjuntamente a paginação inicial do kernel e as tabelas do VM para
   PAE; só então reportar `pae=1` e um limite físico real.
2. Especificar e implementar o ABI versionado `safe_arena`, encaminhando as
   operações ao VM e rejeitando ownership inválido; validar alocar, bind,
   slide, libertar e repetir sem `EBUSY`.
3. Diagnosticar o bloqueio de saída do filho AVX e só declarar sucesso depois
   de o teste completo de `fork`/saída/sinais terminar no convidado.
4. Revalidar FAT/NTFS, AHCI e input/USB separadamente na imagem construída
   sobre a única base permitida.
5. PXE/TFTP/NFS no Master para propagar pesos e imagem aos Slaves.
6. `STATE_SYNC` (pipeline parallelism) já tem tipo de mensagem reservado;
   falta o encadeamento de estados SSM entre estágios.---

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