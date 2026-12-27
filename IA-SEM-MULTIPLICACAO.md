# IA sem multiplicação — pesos ternários `{-1, 0, +1}` no GiroTron MINIX

Documento do motor **minixai** na sua variante **aditiva**: o laço interno dos
produtos matriz-vetor deixa de multiplicar e passa a **somar e subtrair**.

> Contexto geral do subsistema: `MINIXAI.md`.
> Regras do projecto: `PROCEDIMENTO-GERAL.md` (R1–R3).

---

## 1. Princípio: a aritmética não entra no microkernel

A divisão em três níveis é deliberada e não foi violada:

| Nível | O que faz | O que **não** faz |
|---|---|---|
| **Kernel / VM / PM** | mapeamento de janelas, afinidade de CPU, syscalls | nenhuma linha de álgebra de IA |
| **`libminixai`** (user space) | escolhe o kernel pelo formato do tensor e executa | não pede privilégios |
| **`ai_netd` / orquestrador** | declara o formato de cada bloco e troca-o por TCP binário | não converte nada em tempo de execução |

Assim o microkernel continua enxuto e o motor pode ser trocado, testado e
medido fora do MINIX (é o que o `_tools/minixai_selftest.c` faz).

---

## 2. O kernel aditivo

Um peso ternário `w ∈ {-1, 0, +1}` não precisa de multiplicação: só precisa
que o sinal escolha entre **somar**, **subtrair** ou **não fazer nada**.

```c
/* y[i] = ( Σ_{w=+1} x[j]  −  Σ_{w=−1} x[j] ) · gamma[i] */
void minixai_gemv_ternary(float *restrict y, const int8_t *restrict w,
                          const float *restrict gamma,
                          const float *restrict x, int m, int n)
{
    for (i = 0; i < m; i++) {
        const int8_t *row = w + i * n;
        float pos = 0.0f, neg = 0.0f;

        for (j = 0; j < n; j++) {
            int8_t wv = row[j];
            float  xv = x[j];

            pos += (wv > 0) ? xv : 0.0f;   /* soma        */
            neg += (wv < 0) ? xv : 0.0f;   /* soma        */
        }
        y[i] = (pos - neg) * gamma[i];      /* subtracção  */
    }
}
```

Contagem de operações por elemento do tensor:

| | denso FP32 | ternário |
|---|---|---|
| multiplicações | `1` (FMA) | **0** |
| somas/subtracções | `1` (FMA funde) | `2` |
| selecção de sinal | — | `1` (`cmov`, sem FP) |
| desquantização | — | `1` por **linha** (`O(m)`, não `O(m·n)`) |

A única multiplicação em ponto flutuante do kernel é a desquantização, uma por
linha. Se `gamma` for **potência de dois**, troca-se por
`ldexpf(y[i], expoente)` e fica-se com **zero multiplicações em todo o
kernel** — o campo está preparado para isso, mas não é o modo por omissão.

Implementação única em `minix/lib/libminixai/kernels.inc`, instanciada duas
vezes (`kernels_scalar.c` → `*_scalar`, `kernels_avx.c` → `*_avx`) e escolhida
por `dispatch.c`.

---

## 3. Quantização ternária (absmean, BitNet b1.58)

Por **linha** da matriz (uma escala por neurónio de saída, não uma global):

```
gamma_i   = mean_j |W[i][j]|
w_t[i][j] = clamp( round( W[i][j] / gamma_i ), -1, +1 )
```

`minixai_quantize_ternary(dst, gamma, src, rows, cols)` devolve `0` e garante
que **todos** os valores ficam em `{-1, 0, +1}` (verificado no self-test).

---

## 4. Despacho por tensor — não é aplicado a tudo

O formato viaja **no protocolo**, por bloco, no campo `quant_mode` do
cabeçalho de fio (`MINIXAI_WIRE_VERSION = 2`, cabeçalho de 42 bytes):

```c
#define MINIXAI_QUANT_FP32     0u
#define MINIXAI_QUANT_INT8     1u
#define MINIXAI_QUANT_TERNARY  2u
```

O receptor compara com o seu próprio modo e **regista** a divergência
(`ai_netd: bloco em modo X, no em modo Y`) em vez de adivinhar.

### Que tensores ficam ternários

Apenas as duas projecções densas, que é onde o custo está:

* `in_w` — projecção de entrada (`2·d_model × d_model`)
* `out_w` — projecção de saída (`d_model × d_model`)

### Que tensores ficam em FP32, e porquê

| Tensor | Porque não |
|---|---|
| `a_log` | define o decaimento `Ā = exp(−exp(a_log)·Δ)`; discretizar mata o estado |
| `d_param` | atalho residual `D·x`; erro aditivo directo na saída |
| `conv_w` / `conv_b` | convolução causal curta (kernel 4); poucos coeficientes, cada um pesa muito |
| `dt_w` / `dt_b` | portas selectivas `Δ`; é o que torna o SSM selectivo |
| `b_w` / `c_w` | `B`/`C` dependentes da entrada; sensíveis |
| `h` (estado) | recorrência; acumula erro ao longo de N passos |

Regra prática: **o que é projecção pode ser ternário; o que é dinâmica de
estado fica em FP32.**

---

## 5. Treino ≠ inferência

| Fase | Comportamento |
|---|---|
| **Inferência** | forward ternário (`gemv_ternary`); nada mais muda |
| **Treino — forward** | ternário (é o que dá o ganho) |
| **Treino — backward** | **sempre FP32**, sobre os pesos densos (`in_w`, `out_w`) |
| **Treino — SGD** | FP32, sobre os pesos densos |
| **Após o SGD** | `minixai_mamba_requantize()` reconstrói os buffers ternários |

É *straight-through estimation*: o gradiente atravessa a quantização como se
ela fosse a identidade. Substituir multiplicações no *backward* com
gradientes pequenos é o caminho conhecido para oscilação e não convergência
num SSM — por isso não se faz.

Os **10** pares (parâmetro, gradiente) do modelo continuam validados contra
diferenças finitas **com o modo ternário activo**, porque o *backward* não
depende do modo.

---

## 6. API

```c
/* escolhe o formato do forward (0 = ok, -1 = modo não suportado) */
int  minixai_mamba_set_quant_mode(minixai_mamba_t *m, int mode);

/* reconstrói os buffers quantizados a partir dos FP32 (idempotente) */
int  minixai_mamba_requantize(minixai_mamba_t *m);

/* modo activo */
int  minixai_mamba_quant_mode(const minixai_mamba_t *m);

/* kernels */
void minixai_gemv_ternary(float *y, const int8_t *w, const float *gamma,
                          const float *x, int m, int n);
int  minixai_quantize_ternary(int8_t *dst, float *gamma,
                              const float *src, int rows, int cols);
const char *minixai_quant_name(int mode);   /* "ternary(add/sub)" */
```

No daemon:

```
ai_netd --role master --nodes 2 --rounds 200 --quant ternary
ai_netd --role slave  --master 10.0.0.1   --quant ternary
```

---

## 7. Zero-copy preservado

O `quant_mode` é **um campo do cabeçalho**, não uma transformação. Os blocos
continuam a ser escritos pelo `ai_netd` directamente em
`arena + dst_offset`, sem `malloc` por pacote e sem conversão em runtime. A
única mudança no caminho de dados é qual kernel lê a arena.

---

## 8. Evidência

| Prova | Comando | Resultado |
|---|---|---|
| Pesos ternários em `{-1,0,+1}` | `minixai_selftest` | ok |
| Erro relativo do GEMV ternário vs denso | `minixai_selftest` | `2.849e-02` (≈2,8 %, esperado em b1.58) |
| O modo muda mesmo o *forward* | `_tools/minixai_mode_diff.c` | diferença total `1.973e-02` entre FP32 e ternário |
| Gradientes (10 famílias) com ternário activo | `minixai_selftest` | `RESULTADO: OK` (AVX e ANSI) |
| Cluster com `--quant ternary` | `ai_netd` master+slave, 30 rondas | master e slave terminam com o **mesmo checksum** |
| Cabeçalho de fio | `_tools/minixai_abi_size.c` | `hdr=42 ver=2` |
| Compilação cruzada MINIX | `_tools/tmp-build-minixai.sh` | `ai_netd` 260 KB, `minixai` 247 KB, ELF i386 |

Reproduzir:

```sh
cd minix/lib/libminixai
gcc -std=c99 -O2 -I. -o /tmp/st ../../../_tools/minixai_selftest.c \
    kernels_scalar.c kernels_avx.c dispatch.c model.c -lm
/tmp/st                                   # avx+fma
MINIXAI_FORCE_SCALAR=1 /tmp/st            # ANSI C
gcc -std=c99 -O2 -I. -o /tmp/md ../../../_tools/minixai_mode_diff.c \
    kernels_scalar.c kernels_avx.c dispatch.c model.c -lm && /tmp/md
```

---

## 9. Limitações (ditas por inteiro)

1. **Sem `ymm` no MINIX.** O GCC 4.5.4 aceita `-mavx -mfma` mas o vectorizador
   só emite SSE; o `objdump` confirma **zero** `ymm`/`vfmadd`. O ganho deste
   documento é **algorítmico** (eliminar multiplicações) e não depende do
   vectorizador — mas o factor de 4× de largura não existe.
2. **Estado e dinâmica em FP32.** A memória não é poupada (os buffers densos
   continuam a existir); só o *forward* usa os ternários. Empacotar em 2 bits
   e libertar os densos exigiria passar o *backward* a ler os ternários.
3. **INT8 é global, não por linha** (`gemv_int8` usa uma escala única). Um
   INT8 por linha melhoraria a precisão; não foi feito por não haver ganho
   face ao ternário neste modelo.
4. **`gamma` potência de dois não está ligado** por omissão (o `ldexpf` está
   previsto, não activo).
5. **`dt_rank` continua ignorado** (projecção full-rank — ver `MINIXAI.md` §2).

---

## 10. Próximos passos

1. Empacotar os ternários em **2 bits** (`4 pesos/byte`) e libertar
   `in_w`/`out_w` densos no modo de inferência pura; só então a RAM baixa ~16×.
2. `gamma` como expoente inteiro → `ldexpf`, **zero multiplicações** em todo o
   kernel.
3. Fundir convolução causal + projecção selectiva num único kernel aditivo.
4. INT8 por linha para `conv_w`/`dt_*` (são pequenos; cabe a escala).
5. Medir GFLOP/s do caminho ternário vs denso no `minixai bench`.---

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