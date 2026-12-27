# AVX e XSAVE no GiroTron MINIX

Atualizado em 2026-12-06 08:25 -03:00.

Este documento reune a logica e os listados completos de codigo que compoem o
caminho AVX desta arvore. As listagens sao copias para consulta: os arquivos
originais indicados em cada titulo continuam sendo as fontes canonicas usadas
no build. Nao apague nem substitua os fontes/patches por este Markdown.

## Duas camadas que precisam funcionar juntas

1. **Estado AVX no kernel:** verifica CPU/XSAVE, habilita `CR4.OSXSAVE` e XCR0
   para x87/SSE/YMM, e salva/restaura o estado estendido de cada processo em
   troca de contexto, `fork`, sinal e `mcontext`.
2. **Kernels SIMD do MINIXAI:** compila uma instancia numerica com AVX/FMA e
   so a despacha quando CPUID e XGETBV confirmam que CPU e sistema operacional
   suportam e preservam o estado YMM. Caso contrario, usa a instancia escalar.

AVX no manifesto ou a presenca de instrucoes AVX no binario nao provam que a
imagem inicializou o caminho AVX em runtime. A resposta `SYS_AI` e os testes
funcionais precisam ser verificados separadamente.

## Sequencia de habilitacao e estado do FPU

- O kernel pede a folha maxima de CPUID e verifica as flags XSAVE (leaf 1 ECX
  bit 26) e AVX (leaf 1 ECX bit 28); tambem verifica suporte aos componentes
  x87/SSE/YMM em CPUID leaf `0x0d`.
- O espaco de estado definido e `0x7` (x87 + SSE + YMM), com area de 832 bytes
  (512 bytes do estado legado + 320 bytes de extensao) alinhada a 64 bytes.
- O kernel liga `CR4.OSXSAVE` antes de executar `XSETBV(0, 0x7)`. Se os testes
  de capacidade falham, a flag AVX do kernel fica desligada e segue o caminho
  FXSAVE/FSAVE existente.
- Com suporte, `XSAVE` grava o estado corrente; `XRSTOR` restaura o estado. Um
  processo que ainda nao usou FPU recebe estado limpo.
- `fork` copia a area estendida. `sigsend`/`sigreturn` e
  `get/set mcontext` copiam tambem os 320 bytes que nao cabem no formato legado
  de 512 bytes.
- A consulta `SYS_AI` informa AVX somente quando o kernel marcou XSAVE/AVX
  habilitado.

### Escolha do kernel numerico MINIXAI

`dispatch.c` toma uma decisao preguiçosa uma vez por processo e exige todas as
condicoes: CPUID.1 AVX, OSXSAVE, FMA e XGETBV(0) com bits XMM e YMM (1 e 2).
`MINIXAI_FORCE_SCALAR=1` força o caminho ANSI C para testes A/B. O arquivo
`kernels_avx.c` inclui `kernels.inc` sob um macro de nomes `_avx`; o mesmo corpo
de funcoes e compilado como escalar e AVX, reduzindo divergencia semantica. No
alvo i386, `Makefile.inc` usa `-O3 -mavx -mfma -ftree-vectorize`; os intrinsics
nao sao usados porque o GCC 4.5.4 deste MINIX nao fornece `immintrin.h`.

### Integracao no build

O script [apply-girotron-minix-patches.sh](./minix/patches/apply-girotron-minix-patches.sh)
aplica `minix-3.3.0-xsave-avx.patch` quando `GIROTRON_AVX=1` (padrao do script).
O Makefile comum do MINIXAI inclui `kernels_scalar.c`, `kernels_avx.c`,
`dispatch.c` e `model.c`, compilando a variante AVX com as flags acima.
Desligar apenas o indicador, sem retirar chamadas AVX e sem preservar
XSAVE/XRSTOR, nao e uma configuracao segura.

## Resultado e limites

Atualizacao final de 2026-12-06: os testes visiveis da candidata PAE/AVX v5
terminaram em FAIL apos seis minutos sem interface. QMP repetiu a posição
`MOV %eax,%CR4`, com `EAX=0x000406b0` e `CR4=0x000006b0`, antes de
`CR4.OSXSAVE` e `XSETBV`. O teste auxiliar sem XSAVE nao chegou a confirmar
boot completo. Portanto, AVX nao pode ser declarado aprovado nesta imagem.

O caminho AVX tem historico de auditorias em que valores YMM foram observados,
mas o teste externo terminou com codigo 240. Isso nao foi registrado como
validacao completa. Nao declare AVX aprovado somente por a interface iniciar,
por CPUID anunciar AVX, por o kernel compilar ou por o manifesto listar a
feature. Use [limites.md](./limites.md) para o estado e a imagem exatos.

## Listagens completas de codigo

As secoes abaixo sao reproducoes integrais dos arquivos de implementacao
relevantes. Atualize esta documentacao quando qualquer fonte listada mudar.

### Patch kernel XSAVE/AVX

Fonte canonica: [minix-3.3.0-xsave-avx.patch](./minix/patches/minix-3.3.0-xsave-avx.patch).

### Instancia AVX dos kernels

Fonte canonica: [kernels_avx.c](./minix/lib/libminixai/kernels_avx.c).

### Corpo comum escalar/AVX

Fonte canonica: [kernels.inc](./minix/lib/libminixai/kernels.inc).

### Selecao segura entre AVX e escalar

Fonte canonica: [dispatch.c](./minix/lib/libminixai/dispatch.c).

### Declaracoes privadas das instancias

Fonte canonica: [kernels_impl.h](./minix/lib/libminixai/kernels_impl.h).

### Regras de compilacao

Fonte canonica: [Makefile.inc](./minix/lib/libminixai/Makefile.inc).

#### Codigo integral: Patch kernel XSAVE/AVX

Origem: `minix/patches/minix-3.3.0-xsave-avx.patch`.

````diff
--- a/minix/include/arch/i386/include/fpu.h
+++ b/minix/include/arch/i386/include/fpu.h
@@ -40,5 +40,6 @@
 /* Size of xfp_save structure. */
 #define FPU_XFP_SIZE		512
+#define FPU_XSAVE_SIZE		832
 
 union fpu_state_u {
 	struct fpu_regs_s fpu_regs;
--- a/minix/kernel/arch/i386/include/archconst.h
+++ b/minix/kernel/arch/i386/include/archconst.h
@@ -108,6 +108,6 @@
 
-/* fpu context should be saved in 16-byte aligned memory */
+/* fpu context should be saved in 64-byte aligned memory */
-#define FPUALIGN		16
+#define FPUALIGN		64
 
 /* Poweroff 16-bit code address */
 #define BIOS_POWEROFF_ENTRY 0x1000
--- a/minix/kernel/arch/i386/include/arch_proto.h
+++ b/minix/kernel/arch/i386/include/arch_proto.h
@@ -108,6 +108,7 @@
 int fxrstor(void *);
 int __fxrstor_end(void *);
 int frstor(void *);
+int fpu_avx_enabled(void);
 int __frstor_end(void *);
 int __frstor_failure(void *);
 unsigned short fnstsw(void);
--- a/minix/kernel/arch/i386/arch_system.c
+++ b/minix/kernel/arch/i386/arch_system.c
@@ -28,6 +28,7 @@
 #endif
 
 static int osfxsr_feature; /* FXSAVE/FXRSTOR instructions support (SSEx) */
+static int osxsave_avx_feature;
 
 /* set MP and NE flags to handle FPU exceptions in native mode. */
 #define CR0_MP_NE	0x0022
@@ -36,6 +37,51 @@
 #define CR4_OSFXSR	(1L<<9)
 /* set OSXMMEXCPT[bit 10] if we provide #XM handler. */
 #define CR4_OSXMMEXCPT	(1L<<10)
+#define CR4_OSXSAVE	(1L<<18)
+
+#define XSTATE_X87	(1u << 0)
+#define XSTATE_SSE	(1u << 1)
+#define XSTATE_YMM	(1u << 2)
+#define XSTATE_AVX_MASK	(XSTATE_X87 | XSTATE_SSE | XSTATE_YMM)
+
+static void cpuid_subleaf(u32_t leaf, u32_t subleaf, u32_t *a, u32_t *b,
+	u32_t *c, u32_t *d)
+{
+	__asm__ volatile("cpuid"
+		: "=a"(*a), "=b"(*b), "=c"(*c), "=d"(*d)
+		: "a"(leaf), "c"(subleaf));
+}
+
+static int enable_xsave_avx(void)
+{
+	u32_t a, b, c, d;
+	u32_t cr4;
+
+	cpuid_subleaf(0, 0, &a, &b, &c, &d);
+	if (a < 0x0d)
+		return 0;
+
+	cpuid_subleaf(1, 0, &a, &b, &c, &d);
+	if ((c & (1u << 26)) == 0 || (c & (1u << 28)) == 0)
+		return 0;
+
+	cpuid_subleaf(0x0d, 0, &a, &b, &c, &d);
+	if ((a & XSTATE_AVX_MASK) != XSTATE_AVX_MASK ||
+	    c < FPU_XSAVE_SIZE)
+		return 0;
+
+	cr4 = read_cr4();
+	write_cr4(cr4 | CR4_OSXSAVE);
+	__asm__ volatile("xsetbv" : : "c"(0u), "a"(XSTATE_AVX_MASK),
+		"d"(0u) : "memory");
+
+	return 1;
+}
+
+int fpu_avx_enabled(void)
+{
+	return osxsave_avx_feature;
+}
 
 void * k_stacks;
 
@@ -71,6 +123,8 @@
 			write_cr4(cr4);
 			osfxsr_feature = 1;
+			osxsave_avx_feature = enable_xsave_avx();
 		} else {
+			osxsave_avx_feature = 0;
 			osfxsr_feature = 0;
 		}
 	} else {
@@ -78,4 +131,5 @@
 		get_cpulocal_var(fpu_presence) = 0;
+		osxsave_avx_feature = 0;
                 osfxsr_feature = 0;
                 return;
         }
@@ -96,6 +150,10 @@
 	assert(state);
 
-	if(osfxsr_feature) {
+	if (osxsave_avx_feature) {
+		u32_t mask = XSTATE_AVX_MASK;
+		__asm__ volatile("xsave (%0)" : : "r"(state), "a"(mask),
+			"d"(0u) : "memory");
+	} else if(osfxsr_feature) {
 		fxsave(state);
 	} else {
 		fnsave(state);
@@ -149 +203 @@
-static char fpu_state[NR_PROCS][FPU_XFP_SIZE] __aligned(FPUALIGN);
+static char fpu_state[NR_PROCS][FPU_XSAVE_SIZE] __aligned(FPUALIGN);
@@ -163 +217 @@
-		memset(v, 0, FPU_XFP_SIZE);
+		memset(v, 0, FPU_XSAVE_SIZE);
@@ -199,10 +253,20 @@
 	assert(state);
 
 	if(!proc_used_fpu(pr)) {
-		fninit();
+		if (osxsave_avx_feature) {
+			memset(state, 0, FPU_XSAVE_SIZE);
+			__asm__ volatile("xrstor (%0)" : : "r"(state),
+				"a"(XSTATE_AVX_MASK), "d"(0u) : "memory");
+		} else {
+			fninit();
+		}
 		pr->p_misc_flags |= MF_FPU_INITIALIZED;
 	} else {
-		if(osfxsr_feature) {
+		if (osxsave_avx_feature) {
+			__asm__ volatile("xrstor (%0)" : : "r"(state),
+				"a"(XSTATE_AVX_MASK), "d"(0u) : "memory");
+			failed = 0;
+		} else if(osfxsr_feature) {
 			failed = fxrstor(state);
 		} else {
 			failed = frstor(state);
--- a/minix/kernel/system/do_fork.c
+++ b/minix/kernel/system/do_fork.c
@@ -64,4 +64,4 @@
   rpc->p_seg.fpu_state = old_fpu_save_area_p;
   if(proc_used_fpu(rpp))
-	memcpy(rpc->p_seg.fpu_state, rpp->p_seg.fpu_state, FPU_XFP_SIZE);
+	memcpy(rpc->p_seg.fpu_state, rpp->p_seg.fpu_state, FPU_XSAVE_SIZE);
 #endif
--- a/minix/kernel/system/do_ai.c
+++ b/minix/kernel/system/do_ai.c
@@ -1,4 +1,5 @@
 #include "kernel/system.h"
 #include <minix/minixai.h>
+#include "arch_proto.h"
 #ifdef CONFIG_SMP
 #include "kernel/smp.h"
@@ -31,1 +32,1 @@
-		m_ptr->m_lsys_krn_ai.avx = 0;
+		m_ptr->m_lsys_krn_ai.avx = fpu_avx_enabled();
--- a/sys/arch/i386/include/signal.h
+++ b/sys/arch/i386/include/signal.h
@@ -116,2 +116,3 @@
 	int sc_magic;
+	char sc_fpu_xsave_ext[320];
 #endif /* defined(__minix) */
--- a/sys/arch/i386/include/mcontext.h
+++ b/sys/arch/i386/include/mcontext.h
@@ -98,3 +98,4 @@
 	int	mc_magic;
 	int	mc_flags;
+	char	mc_xsave_ext[320];
 #endif
--- a/minix/kernel/system/do_sigsend.c
+++ b/minix/kernel/system/do_sigsend.c
@@ -87 +87,3 @@
 	memcpy(&fr.sf_sc.sc_fpu_state, rp->p_seg.fpu_state, FPU_XFP_SIZE);
+	memcpy(fr.sf_sc.sc_fpu_xsave_ext, rp->p_seg.fpu_state + FPU_XFP_SIZE,
+	    FPU_XSAVE_SIZE - FPU_XFP_SIZE);
--- a/minix/kernel/system/do_sigreturn.c
+++ b/minix/kernel/system/do_sigreturn.c
@@ -88 +88,3 @@
 	memcpy(rp->p_seg.fpu_state, &sc.sc_fpu_state, FPU_XFP_SIZE);
+	memcpy(rp->p_seg.fpu_state + FPU_XFP_SIZE, sc.sc_fpu_xsave_ext,
+	    FPU_XSAVE_SIZE - FPU_XFP_SIZE);
--- a/minix/kernel/system/do_mcontext.c
+++ b/minix/kernel/system/do_mcontext.c
@@ -55 +55,3 @@
 	memcpy(&(mc.__fpregs.__fp_reg_set), rp->p_seg.fpu_state, FPU_XFP_SIZE);
+	memcpy(mc.mc_xsave_ext, rp->p_seg.fpu_state + FPU_XFP_SIZE,
+	    FPU_XSAVE_SIZE - FPU_XFP_SIZE);
@@ -96 +97,3 @@
 	memcpy(rp->p_seg.fpu_state, &(mc.__fpregs.__fp_reg_set), FPU_XFP_SIZE);
+	memcpy(rp->p_seg.fpu_state + FPU_XFP_SIZE, mc.mc_xsave_ext,
+	    FPU_XSAVE_SIZE - FPU_XFP_SIZE);
````

#### Codigo integral: Instancia AVX dos kernels

Origem: `minix/lib/libminixai/kernels_avx.c`.

````c
/*
 * kernels_avx.c -- instancia AVX/FMA dos kernels.
 *
 * O toolchain do MINIX 3.3 e GCC 4.5.4, que nao reconhece -mavx2 nem traz
 * <immintrin.h>; reconhece, isso sim, -mavx e -mfma. Por isso nao se usam
 * intrinsics: o MESMO texto de kernels.inc (com as mesmas restricoes
 * `restrict`) e compilado com -O3 -mavx -mfma -ftree-vectorize e o GCC
 * vectoriza os lacos em ymm com FMA.
 *
 * Este objecto so pode ser chamado depois de dispatch.c provar, por
 * CPUID/XGETBV, que o kernel ligou XSAVE e guarda o estado YMM; caso
 * contrario o processo levaria #UD.
 */

#define MINIXAI_FN(name) name##_avx

#include "kernels.inc"
````

#### Codigo integral: Corpo comum escalar/AVX

Origem: `minix/lib/libminixai/kernels.inc`.

````c
/*
 * kernels.inc -- corpo dos kernels numericos, incluido duas vezes.
 *
 * Nao tem guardas de inclusao de proposito: e incluido por
 * kernels_scalar.c (nomes publicos) e por kernels_avx.c (nomes com o
 * sufixo _avx, compilados com -mavx -mfma para o GCC vectorizar em ymm).
 *
 * O mesmo texto produz as duas implementacoes, logo a semantica e
 * identica por construcao; so muda o codigo maquina gerado.
 */

#include <stddef.h>
#include <stdint.h>
#include <math.h>

#include "mamba.h"

#define KFN(name) MINIXAI_FN(name)

void
KFN(minixai_axpy)(float *restrict dst, const float *restrict src, float alpha,
	size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] += alpha * src[i];
}

void
KFN(minixai_scale)(float *restrict dst, const float *restrict src, float alpha,
	size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] = alpha * src[i];
}

void
KFN(minixai_add)(float *restrict dst, const float *restrict src, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		dst[i] += src[i];
}

float
KFN(minixai_dot)(const float *a, const float *b, size_t n)
{
	/* Quatro acumuladores quebram a cadeia de dependencia do FMA. */
	float s0 = 0.0f, s1 = 0.0f, s2 = 0.0f, s3 = 0.0f;
	size_t i = 0;

	for (; i + 4 <= n; i += 4) {
		s0 += a[i] * b[i];
		s1 += a[i + 1] * b[i + 1];
		s2 += a[i + 2] * b[i + 2];
		s3 += a[i + 3] * b[i + 3];
	}
	for (; i < n; i++)
		s0 += a[i] * b[i];

	return (s0 + s1) + (s2 + s3);
}

/* 8192 floats = 32 KB: o bloco de x que cabe no L1 tipico de um Xeon. */
#define MINIXAI_GEMV_TILE	8192

void
KFN(minixai_gemv)(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n)
{
	int i, j0;

	if (m <= 0 || n <= 0)
		return;

	for (i = 0; i < m; i++)
		y[i] = 0.0f;

	for (j0 = 0; j0 < n; j0 += MINIXAI_GEMV_TILE) {
		int jend = j0 + MINIXAI_GEMV_TILE;
		int jlen;

		if (jend > n)
			jend = n;
		jlen = jend - j0;

		for (i = 0; i < m; i++) {
			const float *row =
			    w + (size_t)i * (size_t)n + (size_t)j0;
			const float *xb = x + j0;
			float acc = 0.0f;
			int j;

			for (j = 0; j < jlen; j++)
				acc += row[j] * xb[j];
			y[i] += acc;
		}
	}
}

void
KFN(minixai_gemv_acc)(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n)
{
	int i, j0;

	if (m <= 0 || n <= 0)
		return;

	for (j0 = 0; j0 < n; j0 += MINIXAI_GEMV_TILE) {
		int jend = j0 + MINIXAI_GEMV_TILE;
		int jlen;

		if (jend > n)
			jend = n;
		jlen = jend - j0;

		for (i = 0; i < m; i++) {
			const float *row =
			    w + (size_t)i * (size_t)n + (size_t)j0;
			const float *xb = x + j0;
			float acc = 0.0f;
			int j;

			for (j = 0; j < jlen; j++)
				acc += row[j] * xb[j];
			y[i] += acc;
		}
	}
}

void
KFN(minixai_gemv_int8)(float *restrict y, const int8_t *restrict w_q,
	const float *restrict x, float scale, int m, int n)
{
	int i, j0;

	if (m <= 0 || n <= 0)
		return;

	for (i = 0; i < m; i++)
		y[i] = 0.0f;

	for (j0 = 0; j0 < n; j0 += MINIXAI_GEMV_TILE) {
		int jend = j0 + MINIXAI_GEMV_TILE;
		int jlen;

		if (jend > n)
			jend = n;
		jlen = jend - j0;

		for (i = 0; i < m; i++) {
			const int8_t *row =
			    w_q + (size_t)i * (size_t)n + (size_t)j0;
			const float *xb = x + j0;
			float acc = 0.0f;
			int j;

			for (j = 0; j < jlen; j++)
				acc += (float)row[j] * xb[j];
			y[i] += acc * scale;
		}
	}
}

float
KFN(minixai_quantize_int8)(int8_t *restrict dst, const float *restrict src,
	size_t n)
{
	float amax = 0.0f;
	float scale;
	size_t i;

	for (i = 0; i < n; i++) {
		float a = src[i] < 0.0f ? -src[i] : src[i];
		if (a > amax)
			amax = a;
	}

	scale = amax == 0.0f ? 1.0f : amax / 127.0f;

	for (i = 0; i < n; i++) {
		float v = src[i] / scale;
		int q = (int)(v < 0.0f ? v - 0.5f : v + 0.5f);

		if (q > 127)
			q = 127;
		if (q < -127)
			q = -127;
		dst[i] = (int8_t)q;
	}

	return scale;
}

/*
 * GEMV ternario: y[i] = (pos - neg) * scale[i], com pos/neg a acumularem
 * apenas somas de x[j]. Nenhuma multiplicacao dentro do laco interno.
 */
void
KFN(minixai_gemv_ternary)(float *restrict y, const int8_t *restrict w,
	const float *restrict scale, const float *restrict x, int m, int n)
{
	int i, j;

	if (m <= 0 || n <= 0)
		return;

	for (i = 0; i < m; i++) {
		const int8_t *row = w + (size_t)i * (size_t)n;
		float pos = 0.0f;
		float neg = 0.0f;

		for (j = 0; j < n; j++) {
			int8_t wv = row[j];
			float xv = x[j];

			/* {-1,0,+1}: so selecciona o sinal, nunca multiplica. */
			pos += (wv > 0) ? xv : 0.0f;
			neg += (wv < 0) ? xv : 0.0f;
		}
		y[i] = (pos - neg) * scale[i];
	}
}

int
KFN(minixai_quantize_ternary)(int8_t *restrict dst, float *restrict scale,
	const float *restrict src, int rows, int cols)
{
	int i, j;

	if (dst == NULL || scale == NULL || src == NULL || rows <= 0 ||
	    cols <= 0)
		return -1;

	for (i = 0; i < rows; i++) {
		const float *row = src + (size_t)i * (size_t)cols;
		int8_t *out = dst + (size_t)i * (size_t)cols;
		float sum = 0.0f;
		float gamma;

		for (j = 0; j < cols; j++)
			sum += row[j] < 0.0f ? -row[j] : row[j];
		gamma = sum / (float)cols;
		if (gamma <= 0.0f)
			gamma = 1.0f;
		scale[i] = gamma;

		for (j = 0; j < cols; j++) {
			float v = row[j] / gamma;
			int q = (int)(v < 0.0f ? v - 0.5f : v + 0.5f);

			if (q > 1)
				q = 1;
			if (q < -1)
				q = -1;
			out[j] = (int8_t)q;
		}
	}
	return 0;
}

float
KFN(minixai_softplus)(float x)
{
	/* log(1 + e^x), estavel para |x| grande. */
	if (x > 20.0f)
		return x;
	if (x < -20.0f)
		return expf(x);
	return log1pf(expf(x));
}

float
KFN(minixai_silu)(float x)
{
	return x / (1.0f + expf(-x));
}

void
KFN(minixai_softplus_vec)(float *v, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		v[i] = KFN(minixai_softplus)(v[i]);
}

void
KFN(minixai_silu_vec)(float *v, size_t n)
{
	size_t i;

	for (i = 0; i < n; i++)
		v[i] = KFN(minixai_silu)(v[i]);
}

void
KFN(minixai_softmax)(float *v, size_t n)
{
	float mx;
	float sum = 0.0f;
	size_t i;

	if (n == 0)
		return;
	mx = v[0];
	for (i = 1; i < n; i++)
		if (v[i] > mx)
			mx = v[i];
	for (i = 0; i < n; i++) {
		v[i] = expf(v[i] - mx);
		sum += v[i];
	}
	if (sum != 0.0f)
		for (i = 0; i < n; i++)
			v[i] /= sum;
}

#undef KFN
#undef MINIXAI_GEMV_TILE
````

#### Codigo integral: Selecao segura entre AVX e escalar

Origem: `minix/lib/libminixai/dispatch.c`.

````c
/*
 * dispatch.c -- escolha entre a instancia ANSI C e a instancia AVX/FMA.
 *
 * A decisao e tomada uma unica vez por processo (nunca dentro de um laco de
 * calculo) e obedece a tres condicoes, todas obrigatorias:
 *
 *   1. CPUID.1:ECX.AVX (bit 28)      -- o processador tem AVX;
 *   2. CPUID.1:ECX.OSXSAVE (bit 27)  -- o sistema ligou CR4.OSXSAVE;
 *   3. XGETBV(0) bits 1 e 2          -- XMM e YMM estao salvos no contexto.
 *
 * A condicao 2 falharia sempre no MINIX 3.3 original (o fpu_init() so ligava
 * OSFXSR/OSXMMEXCPT). O kernel deste ramo passa a ligar XSAVE/XCR0, mas o
 * gate fica de pe: se o kernel voltar atras, o resultado e o caminho ANSI,
 * nunca um #UD.
 *
 * MINIXAI_FORCE_SCALAR=1 forca o caminho ANSI para os testes A/B.
 */

#include <stdlib.h>

#include "mamba.h"

#include "kernels_impl.h"

static int g_level = -1;

static int
detect(void)
{
	unsigned int eax, ebx, ecx, edx;
	unsigned int lo, hi;
	const char *forced;

	forced = getenv("MINIXAI_FORCE_SCALAR");
	if (forced != NULL && forced[0] != '\0' && forced[0] != '0')
		return MINIXAI_SIMD_SCALAR;

	__asm__ __volatile__("cpuid"
		: "=a"(eax), "=b"(ebx), "=c"(ecx), "=d"(edx)
		: "a"(1u), "c"(0u));

	if (!(ecx & (1u << 28)))	/* AVX */
		return MINIXAI_SIMD_SCALAR;
	if (!(ecx & (1u << 27)))	/* OSXSAVE */
		return MINIXAI_SIMD_SCALAR;
	if (!(ecx & (1u << 12)))	/* FMA */
		return MINIXAI_SIMD_SCALAR;

	__asm__ __volatile__("xgetbv" : "=a"(lo), "=d"(hi) : "c"(0u));
	(void)hi;
	if ((lo & 0x6u) != 0x6u)
		return MINIXAI_SIMD_SCALAR;

	return MINIXAI_SIMD_AVX;
}

int
minixai_simd_level(void)
{
	if (g_level < 0)
		g_level = detect();
	return g_level;
}

const char *
minixai_simd_name(int level)
{
	return level == MINIXAI_SIMD_AVX ? "avx+fma" : "scalar";
}

#define USE_AVX()	(minixai_simd_level() == MINIXAI_SIMD_AVX)

void
minixai_axpy(float *restrict d, const float *restrict s, float a, size_t n)
{
	if (USE_AVX())
		minixai_axpy_avx(d, s, a, n);
	else
		minixai_axpy_scalar(d, s, a, n);
}

void
minixai_scale(float *restrict d, const float *restrict s, float a, size_t n)
{
	if (USE_AVX())
		minixai_scale_avx(d, s, a, n);
	else
		minixai_scale_scalar(d, s, a, n);
}

void
minixai_add(float *restrict d, const float *restrict s, size_t n)
{
	if (USE_AVX())
		minixai_add_avx(d, s, n);
	else
		minixai_add_scalar(d, s, n);
}

float
minixai_dot(const float *a, const float *b, size_t n)
{
	return USE_AVX() ? minixai_dot_avx(a, b, n) : minixai_dot_scalar(a, b, n);
}

void
minixai_gemv(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n)
{
	if (USE_AVX())
		minixai_gemv_avx(y, w, x, m, n);
	else
		minixai_gemv_scalar(y, w, x, m, n);
}

void
minixai_gemv_acc(float *restrict y, const float *restrict w,
	const float *restrict x, int m, int n)
{
	if (USE_AVX())
		minixai_gemv_acc_avx(y, w, x, m, n);
	else
		minixai_gemv_acc_scalar(y, w, x, m, n);
}

void
minixai_gemv_int8(float *restrict y, const int8_t *restrict wq,
	const float *restrict x, float scale, int m, int n)
{
	if (USE_AVX())
		minixai_gemv_int8_avx(y, wq, x, scale, m, n);
	else
		minixai_gemv_int8_scalar(y, wq, x, scale, m, n);
}

void
minixai_gemv_ternary(float *restrict y, const int8_t *restrict w,
	const float *restrict scale, const float *restrict x, int m, int n)
{
	if (USE_AVX())
		minixai_gemv_ternary_avx(y, w, scale, x, m, n);
	else
		minixai_gemv_ternary_scalar(y, w, scale, x, m, n);
}

int
minixai_quantize_ternary(int8_t *restrict dst, float *restrict scale,
	const float *restrict src, int rows, int cols)
{
	return USE_AVX() ?
	    minixai_quantize_ternary_avx(dst, scale, src, rows, cols) :
	    minixai_quantize_ternary_scalar(dst, scale, src, rows, cols);
}

const char *
minixai_quant_name(int mode)
{
	switch (mode) {
	case MINIXAI_QUANT_INT8:
		return "int8";
	case MINIXAI_QUANT_TERNARY:
		return "ternary(add/sub)";
	default:
		return "fp32";
	}
}

float
minixai_quantize_int8(int8_t *restrict d, const float *restrict s, size_t n)
{
	return USE_AVX() ? minixai_quantize_int8_avx(d, s, n) :
	    minixai_quantize_int8_scalar(d, s, n);
}

float
minixai_softplus(float x)
{
	return USE_AVX() ? minixai_softplus_avx(x) : minixai_softplus_scalar(x);
}

float
minixai_silu(float x)
{
	return USE_AVX() ? minixai_silu_avx(x) : minixai_silu_scalar(x);
}

void
minixai_softplus_vec(float *v, size_t n)
{
	if (USE_AVX())
		minixai_softplus_vec_avx(v, n);
	else
		minixai_softplus_vec_scalar(v, n);
}

void
minixai_silu_vec(float *v, size_t n)
{
	if (USE_AVX())
		minixai_silu_vec_avx(v, n);
	else
		minixai_silu_vec_scalar(v, n);
}

void
minixai_softmax(float *v, size_t n)
{
	if (USE_AVX())
		minixai_softmax_avx(v, n);
	else
		minixai_softmax_scalar(v, n);
}

````

#### Codigo integral: Declaracoes privadas das instancias

Origem: `minix/lib/libminixai/kernels_impl.h`.

````c
#ifndef _MINIXAI_KERNELS_IMPL_H
#define _MINIXAI_KERNELS_IMPL_H 1

/*
 * kernels_impl.h -- prototipos privados das duas instancias de kernels.
 *
 * Nao e instalado: so dispatch.c o usa. A API publica (mamba.h) expoe os
 * nomes sem sufixo; os sufixos sao um detalhe de ligacao.
 */

#include <stddef.h>
#include <stdint.h>

#define MINIXAI_DECL(suffix)						\
	void minixai_axpy##suffix(float *restrict, const float *restrict, \
	    float, size_t);						\
	void minixai_scale##suffix(float *restrict, const float *restrict, \
	    float, size_t);						\
	void minixai_add##suffix(float *restrict, const float *restrict, \
	    size_t);							\
	float minixai_dot##suffix(const float *, const float *, size_t);	\
	void minixai_gemv##suffix(float *restrict, const float *restrict, \
	    const float *restrict, int, int);				\
	void minixai_gemv_acc##suffix(float *restrict,			\
	    const float *restrict, const float *restrict, int, int);	\
	void minixai_gemv_int8##suffix(float *restrict,			\
	    const int8_t *restrict, const float *restrict, float, int, int); \
	void minixai_gemv_ternary##suffix(float *restrict,		\
	    const int8_t *restrict, const float *restrict,		\
	    const float *restrict, int, int);				\
	int minixai_quantize_ternary##suffix(int8_t *restrict,		\
	    float *restrict, const float *restrict, int, int);		\
	float minixai_quantize_int8##suffix(int8_t *restrict,		\
	    const float *restrict, size_t);				\
	float minixai_softplus##suffix(float);				\
	float minixai_silu##suffix(float);				\
	void minixai_softplus_vec##suffix(float *, size_t);		\
	void minixai_silu_vec##suffix(float *, size_t);			\
	void minixai_softmax##suffix(float *, size_t);

MINIXAI_DECL(_scalar)
MINIXAI_DECL(_avx)

#undef MINIXAI_DECL

#endif /* _MINIXAI_KERNELS_IMPL_H */
````

#### Codigo integral: Regras de compilacao

Origem: `minix/lib/libminixai/Makefile.inc`.

````make
# Makefile.inc -- pecas comuns a quem liga o motor minixai.
#
# O ai_netd e o minixai compilam estas fontes directamente (nao ha
# biblioteca instalada): evita uma ordem de instalacao fragil no build da
# imagem RAM-root.
#
# kernels_avx.c e compilado com -mavx -mfma para o GCC 4.5.4 vectorizar em
# ymm; dispatch.c so o chama depois de CPUID/XGETBV provarem que o kernel
# guarda o estado YMM.

MINIXAI_LIBDIR=	${NETBSDSRCDIR}/minix/lib/libminixai

.PATH: ${MINIXAI_LIBDIR}

SRCS+=		kernels_scalar.c kernels_avx.c dispatch.c model.c
CPPFLAGS+=	-I${MINIXAI_LIBDIR} -I${NETBSDSRCDIR}/minix/include

.if ${MACHINE_ARCH} == "i386"
COPTS.kernels_avx.c+=	-O3 -mavx -mfma -ftree-vectorize
.endif
````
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