/* Gerado por tmp-jpeg-test.py -- NAO fazer commit deste ficheiro. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <errno.h>

#define EOLITE_IMAGE_MAX_PIXELS 2000000

/*
 * JPEG baseline (2026-12-19, S21): SOF0/SOF1, 8 bits, 1 ou 3 componentes,
 * amostragem 4:4:4/4:2:2/4:2:0, um scan interleaved com Huffman e reinicios
 * opcionais (DRI/RSTn). O JPEG progressivo (SOF2) e os modos sem perdas nao
 * sao suportados -- o Eolita avisa em vez de mostrar lixo. O IDCT e' inteiro
 * (constantes do IJG, sem double): no MINIX/TCG uma IDCT em virgula flutuante
 * por bloco arrastaria o ciclo do desktop.
 */
#define EOLITE_JPEG_MAX_COMPONENTS 3
#define EOLITE_JPEG_MAX_HUFF 4
#define EOLITE_JPEG_CONST_BITS 13
#define EOLITE_JPEG_PASS1_BITS 2
#define EOLITE_JPEG_DESCALE(x, n) (((x) + (1L << ((n) - 1))) >> (n))
#define EOLITE_JPEG_FIX_0_298631336 2446L
#define EOLITE_JPEG_FIX_0_390180644 3196L
#define EOLITE_JPEG_FIX_0_541196100 4433L
#define EOLITE_JPEG_FIX_0_765366865 6270L
#define EOLITE_JPEG_FIX_0_899976223 7373L
#define EOLITE_JPEG_FIX_1_175875602 9633L
#define EOLITE_JPEG_FIX_1_501321110 12299L
#define EOLITE_JPEG_FIX_1_847759065 15137L
#define EOLITE_JPEG_FIX_1_961570560 16069L
#define EOLITE_JPEG_FIX_2_053119869 16819L
#define EOLITE_JPEG_FIX_2_562915447 20995L
#define EOLITE_JPEG_FIX_3_072711026 25172L

typedef struct {
    unsigned char bits[17];       /* bits[len] = codigos desse comprimento */
    unsigned char values[256];
    int maxcode[17];              /* primeiro codigo + quantidade, -1 = vazio */
    int valoffset[17];            /* indice do primeiro valor desse comprimento */
} eolite_jpeg_huff_t;

typedef struct {
    int id;
    int h, v;                     /* amostragem horizontal/vertical (1..4) */
    int tq;                       /* tabela de quantizacao */
    int dc, ac;                   /* tabelas Huffman do scan */
    int pred;                     /* preditor DC */
    unsigned char *plane;         /* amostras 8 bits (blocos alinhados a 8 px) */
    int stride;
} eolite_jpeg_comp_t;

typedef struct {
    const unsigned char *data;
    size_t length;
    size_t pos;
    int width, height;
    int ncomp;
    int scan_done;
    eolite_jpeg_comp_t comp[EOLITE_JPEG_MAX_COMPONENTS];
    unsigned short qt[4][64];
    eolite_jpeg_huff_t dc[EOLITE_JPEG_MAX_HUFF];
    eolite_jpeg_huff_t ac[EOLITE_JPEG_MAX_HUFF];
    int restart_interval;
    int restart_seen;
    int eof;
    unsigned int bitbuf;
    int bitcnt;
} eolite_jpeg_t;

/* Ordem em zigzag (indice do fluxo -> indice natural do bloco 8x8). */
static const unsigned char eolite_jpeg_zigzag[64] = {
     0,  1,  8, 16,  9,  2,  3, 10,
    17, 24, 32, 25, 18, 11,  4,  5,
    12, 19, 26, 33, 40, 48, 41, 34,
    27, 20, 13,  6,  7, 14, 21, 28,
    35, 42, 49, 56, 57, 50, 43, 36,
    29, 22, 15, 23, 30, 37, 44, 51,
    58, 59, 52, 45, 38, 31, 39, 46,
    53, 60, 61, 54, 47, 55, 62, 63
};

/* Tabela Huffman: bits[1..16] (ja' no formato do DHT) + valores. */
static void eolite_jpeg_build_huff(eolite_jpeg_huff_t *h,
    const unsigned char *bits, const unsigned char *values)
{
    int len, k = 0, code = 0;

    h->bits[0] = 0;
    for (len = 1; len <= 16; len++) {
        h->bits[len] = bits[len];
        h->valoffset[len] = k;
        h->maxcode[len] = bits[len] > 0 ? code + bits[len] : -1;
        if (bits[len] > 0)
            memcpy(h->values + k, values + k, bits[len]);
        k += bits[len];
        code = (code + bits[len]) << 1;
    }
}

/* Le o proximo byte do fluxo: 0xFF00 -> 0xFF; RSTn poe restart_seen. */
static int eolite_jpeg_byte(eolite_jpeg_t *j)
{
    int b;
    size_t ffpos;

    if (j->pos >= j->length) {
        j->eof = 1;
        return 0;
    }
    b = j->data[j->pos++];
    if (b != 0xff)
        return b;
    ffpos = j->pos - 1;
    while (j->pos < j->length && j->data[j->pos] == 0xff)
        j->pos++;
    if (j->pos >= j->length) {
        j->eof = 1;
        return 0;
    }
    b = j->data[j->pos++];
    if (b == 0x00)
        return 0xff;
    if (b >= 0xd0 && b <= 0xd7) {
        j->restart_seen = 1;
        return 0;
    }
    j->pos = ffpos;               /* marcador de verdade (EOI...): para aqui */
    j->eof = 1;
    return 0;
}

static int eolite_jpeg_bit(eolite_jpeg_t *j)
{
    if (j->bitcnt <= 0) {
        j->bitbuf = (unsigned int)eolite_jpeg_byte(j);
        j->bitcnt = 8;
    }
    j->bitcnt--;
    return (int)((j->bitbuf >> j->bitcnt) & 1U);
}

static int eolite_jpeg_bits(eolite_jpeg_t *j, int count)
{
    int value = 0;

    while (count-- > 0)
        value = (value << 1) | eolite_jpeg_bit(j);
    return value;
}

static int eolite_jpeg_extend(int value, int bits)
{
    if (bits <= 0)
        return 0;
    if (value < (1 << (bits - 1)))
        value += 1 - (1 << bits);
    return value;
}

static int eolite_jpeg_huff(eolite_jpeg_t *j, const eolite_jpeg_huff_t *h)
{
    int len, code = 0;

    for (len = 1; len <= 16; len++) {
        code = (code << 1) | eolite_jpeg_bit(j);
        if (h->maxcode[len] >= 0 && code < h->maxcode[len])
            return h->values[h->valoffset[len] + code -
                (h->maxcode[len] - h->bits[len])];
    }
    return -1;
}

/* Depois de cada intervalo de reinicio: procura o marcador RSTn. */
static int eolite_jpeg_restart(eolite_jpeg_t *j)
{
    int guard;

    j->bitcnt = 0;
    if (j->restart_seen) {
        j->restart_seen = 0;
        return 0;
    }
    for (guard = 0; guard < 16; guard++) {
        int b;

        if (j->pos >= j->length)
            return -1;
        b = j->data[j->pos++];
        if (b != 0xff)
            continue;
        while (j->pos < j->length && j->data[j->pos] == 0xff)
            j->pos++;
        if (j->pos >= j->length)
            return -1;
        b = j->data[j->pos++];
        if (b >= 0xd0 && b <= 0xd7)
            return 0;
        if (b == 0x00)
            continue;
        return -1;
    }
    return -1;
}

/* IDCT 8x8 inteira (estrutura do jidctint do IJG): coef -> 8 linhas em out. */
static void eolite_jpeg_idct(const short *coef, unsigned char *out, int stride)
{
    long tmp0, tmp1, tmp2, tmp3, tmp10, tmp11, tmp12, tmp13;
    long z1, z2, z3, z4, z5;
    short ws[64];
    int ctr, i;

    /* Passagem 1: colunas (com o atalho do DC sozinho). */
    for (ctr = 0; ctr < 8; ctr++) {
        const short *in = coef + ctr;
        short *w = ws + ctr;

        if (in[8] == 0 && in[16] == 0 && in[24] == 0 && in[32] == 0 &&
            in[40] == 0 && in[48] == 0 && in[56] == 0) {
            short dc = (short)(in[0] << EOLITE_JPEG_PASS1_BITS);

            for (i = 0; i < 8; i++)
                w[i * 8] = dc;
            continue;
        }
        z2 = in[16]; z3 = in[48];
        z1 = (z2 + z3) * EOLITE_JPEG_FIX_0_541196100;
        tmp2 = z1 + z3 * (-EOLITE_JPEG_FIX_1_847759065);
        tmp3 = z1 + z2 * EOLITE_JPEG_FIX_0_765366865;
        z2 = in[0]; z3 = in[32];
        tmp0 = (z2 + z3) << EOLITE_JPEG_CONST_BITS;
        tmp1 = (z2 - z3) << EOLITE_JPEG_CONST_BITS;
        tmp10 = tmp0 + tmp3; tmp13 = tmp0 - tmp3;
        tmp11 = tmp1 + tmp2; tmp12 = tmp1 - tmp2;

        tmp0 = in[56]; tmp1 = in[40]; tmp2 = in[24]; tmp3 = in[8];
        z1 = tmp0 + tmp3; z2 = tmp1 + tmp2; z3 = tmp0 + tmp2; z4 = tmp1 + tmp3;
        z5 = (z3 + z4) * EOLITE_JPEG_FIX_1_175875602;
        tmp0 *= EOLITE_JPEG_FIX_0_298631336;
        tmp1 *= EOLITE_JPEG_FIX_2_053119869;
        tmp2 *= EOLITE_JPEG_FIX_3_072711026;
        tmp3 *= EOLITE_JPEG_FIX_1_501321110;
        z1 *= -EOLITE_JPEG_FIX_0_899976223;
        z2 *= -EOLITE_JPEG_FIX_2_562915447;
        z3 *= -EOLITE_JPEG_FIX_1_961570560;
        z4 *= -EOLITE_JPEG_FIX_0_390180644;
        z3 += z5; z4 += z5;
        tmp0 += z1 + z3; tmp1 += z2 + z4;
        tmp2 += z2 + z3; tmp3 += z1 + z4;

        w[0] = (short)EOLITE_JPEG_DESCALE(tmp10 + tmp3,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[56] = (short)EOLITE_JPEG_DESCALE(tmp10 - tmp3,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[8] = (short)EOLITE_JPEG_DESCALE(tmp11 + tmp2,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[48] = (short)EOLITE_JPEG_DESCALE(tmp11 - tmp2,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[16] = (short)EOLITE_JPEG_DESCALE(tmp12 + tmp1,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[40] = (short)EOLITE_JPEG_DESCALE(tmp12 - tmp1,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[24] = (short)EOLITE_JPEG_DESCALE(tmp13 + tmp0,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
        w[32] = (short)EOLITE_JPEG_DESCALE(tmp13 - tmp0,
            EOLITE_JPEG_CONST_BITS - EOLITE_JPEG_PASS1_BITS);
    }
    /* Passagem 2: linhas + nivelamento (+128) e limite 0..255. */
    for (ctr = 0; ctr < 8; ctr++) {
        const short *in = ws + ctr * 8;
        unsigned char *p = out + (size_t)ctr * (size_t)stride;
        long v;

        if (in[1] == 0 && in[2] == 0 && in[3] == 0 && in[4] == 0 &&
            in[5] == 0 && in[6] == 0 && in[7] == 0) {
            /* in[0] ja' vem escalado por 1 << PASS1_BITS da 1.a passagem
             * (atalho da coluna DC ou DESCALE com CONST_BITS-PASS1_BITS);
             * nao se volta a multiplicar -- o jidctint do IJG faz so'
             * DESCALE(ws[0], PASS1_BITS+3). */
            int dc = (int)EOLITE_JPEG_DESCALE((long)in[0],
                EOLITE_JPEG_PASS1_BITS + 3) + 128;

            if (dc < 0) dc = 0;
            if (dc > 255) dc = 255;
            for (i = 0; i < 8; i++)
                p[i] = (unsigned char)dc;
            continue;
        }
        z2 = in[2]; z3 = in[6];
        z1 = (z2 + z3) * EOLITE_JPEG_FIX_0_541196100;
        tmp2 = z1 + z3 * (-EOLITE_JPEG_FIX_1_847759065);
        tmp3 = z1 + z2 * EOLITE_JPEG_FIX_0_765366865;
        tmp0 = ((long)in[0] + (long)in[4]) << EOLITE_JPEG_CONST_BITS;
        tmp1 = ((long)in[0] - (long)in[4]) << EOLITE_JPEG_CONST_BITS;
        tmp10 = tmp0 + tmp3; tmp13 = tmp0 - tmp3;
        tmp11 = tmp1 + tmp2; tmp12 = tmp1 - tmp2;

        tmp0 = in[7]; tmp1 = in[5]; tmp2 = in[3]; tmp3 = in[1];
        z1 = tmp0 + tmp3; z2 = tmp1 + tmp2; z3 = tmp0 + tmp2; z4 = tmp1 + tmp3;
        z5 = (z3 + z4) * EOLITE_JPEG_FIX_1_175875602;
        tmp0 *= EOLITE_JPEG_FIX_0_298631336;
        tmp1 *= EOLITE_JPEG_FIX_2_053119869;
        tmp2 *= EOLITE_JPEG_FIX_3_072711026;
        tmp3 *= EOLITE_JPEG_FIX_1_501321110;
        z1 *= -EOLITE_JPEG_FIX_0_899976223;
        z2 *= -EOLITE_JPEG_FIX_2_562915447;
        z3 *= -EOLITE_JPEG_FIX_1_961570560;
        z4 *= -EOLITE_JPEG_FIX_0_390180644;
        z3 += z5; z4 += z5;
        tmp0 += z1 + z3; tmp1 += z2 + z4;
        tmp2 += z2 + z3; tmp3 += z1 + z4;

        v = EOLITE_JPEG_DESCALE(tmp10 + tmp3,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[0] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp10 - tmp3,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[7] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp11 + tmp2,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[1] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp11 - tmp2,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[6] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp12 + tmp1,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[2] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp12 - tmp1,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[5] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp13 + tmp0,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[3] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
        v = EOLITE_JPEG_DESCALE(tmp13 - tmp0,
            EOLITE_JPEG_CONST_BITS + EOLITE_JPEG_PASS1_BITS + 3) + 128;
        p[4] = (unsigned char)(v < 0 ? 0 : (v > 255 ? 255 : v));
    }
}

/* Descodifica o scan (Huffman + desquantizacao + IDCT) para os planos. */
static int eolite_jpeg_decode_scan(eolite_jpeg_t *j, int ns,
    const int *scan_comp, int mcu_cols, int mcu_rows)
{
    int mcu, total = mcu_cols * mcu_rows;
    short block[64];

    for (mcu = 0; mcu < total; mcu++) {
        int ci;

        if (j->restart_interval > 0 && mcu > 0 &&
            mcu % j->restart_interval == 0) {
            int k;

            if (eolite_jpeg_restart(j) != 0)
                return -1;
            for (k = 0; k < j->ncomp; k++)
                j->comp[k].pred = 0;
        }
        for (ci = 0; ci < ns; ci++) {
            eolite_jpeg_comp_t *c = &j->comp[scan_comp[ci]];
            int bh_max = ns > 1 ? c->h : 1;
            int bv_max = ns > 1 ? c->v : 1;
            int bh, bv;

            for (bv = 0; bv < bv_max; bv++) {
                for (bh = 0; bh < bh_max; bh++) {
                    int bx, by, k;

                    if (ns > 1) {
                        bx = (mcu % mcu_cols) * c->h + bh;
                        by = (mcu / mcu_cols) * c->v + bv;
                    } else {
                        bx = mcu % mcu_cols;
                        by = mcu / mcu_cols;
                    }
                    memset(block, 0, sizeof(block));
                    k = eolite_jpeg_huff(j, &j->dc[c->dc]);
                    if (k < 0)
                        return -1;
                    c->pred += eolite_jpeg_extend(eolite_jpeg_bits(j, k), k);
                    block[0] = (short)(c->pred * (int)j->qt[c->tq][0]);
                    k = 1;
                    while (k < 64) {
                        int rs = eolite_jpeg_huff(j, &j->ac[c->ac]);
                        int s, r, natural;

                        if (rs < 0)
                            return -1;
                        s = rs & 15;
                        r = rs >> 4;
                        if (s == 0) {
                            if (r == 15) {
                                k += 16;
                                continue;
                            }
                            break;      /* EOB */
                        }
                        k += r;
                        if (k > 63)
                            break;
                        natural = eolite_jpeg_zigzag[k];
                        block[natural] = (short)(
                            eolite_jpeg_extend(eolite_jpeg_bits(j, s), s) *
                            (int)j->qt[c->tq][natural]);
                        k++;
                    }
                    if (j->eof)
                        return -1;
                    /* Os planos sao alinhados a blocos de 8 px (ver o SOS):
                     * bx/ by nunca passam do fim do plano. */
                    eolite_jpeg_idct(block,
                        c->plane + (size_t)(by * 8) * (size_t)c->stride +
                            (size_t)(bx * 8), c->stride);
                }
            }
        }
    }
    return 0;
}

static void eolite_jpeg_free_planes(eolite_jpeg_t *j)
{
    int k;

    for (k = 0; k < EOLITE_JPEG_MAX_COMPONENTS; k++) {
        free(j->comp[k].plane);
        j->comp[k].plane = NULL;
    }
}

/*
 * JPEG baseline -> 0x00RRGGBB. Devolve 0, -ENOMEM (demasiado grande/sem
 * memoria) ou -EINVAL (progressivo, corrompido, 4 componentes...).
 */
static int eolite_image_decode_jpeg(const unsigned char *data, size_t length,
    uint32_t **out_pixels, int *out_width, int *out_height)
{
    eolite_jpeg_t j;
    int max_h = 1, max_v = 1;
    int mcu_cols = 0, mcu_rows = 0;
    uint32_t *pixels = NULL;
    int result = -EINVAL;

    if (length < 4 || data[0] != 0xff || data[1] != 0xd8)
        return -EINVAL;
    memset(&j, 0, sizeof(j));
    j.data = data;
    j.length = length;
    j.pos = 2;

    while (j.pos + 1 < length) {
        int marker, k;
        size_t seglen, segend, p;

        if (data[j.pos] != 0xff) {
            j.pos++;
            continue;
        }
        while (j.pos < length && data[j.pos] == 0xff)
            j.pos++;
        if (j.pos >= length)
            break;
        marker = data[j.pos++];
        if (marker == 0xd8 || marker == 0x01 ||
            (marker >= 0xd0 && marker <= 0xd7))
            continue;
        if (marker == 0xd9)
            break;
        if (j.pos + 2 > length)
            goto done;
        seglen = ((size_t)data[j.pos] << 8) | (size_t)data[j.pos + 1];
        if (seglen < 2 || j.pos + seglen > length)
            goto done;
        p = j.pos + 2;
        segend = j.pos + seglen;
        if (marker == 0xdb) {           /* DQT */
            while (p < segend) {
                int pq = data[p] >> 4, tq = data[p] & 15;

                p++;
                if (tq > 3)
                    goto done;
                for (k = 0; k < 64; k++) {
                    if (pq != 0) {
                        if (p + 1 >= segend)
                            goto done;
                        j.qt[tq][eolite_jpeg_zigzag[k]] = (unsigned short)(
                            ((unsigned)data[p] << 8) | data[p + 1]);
                        p += 2;
                    } else {
                        if (p >= segend)
                            goto done;
                        j.qt[tq][eolite_jpeg_zigzag[k]] = data[p++];
                    }
                }
            }
        } else if (marker == 0xc0 || marker == 0xc1) {  /* SOF0/SOF1 */
            int n;

            if (segend - p < 6 || data[p] != 8)
                goto done;
            j.height = ((int)data[p + 1] << 8) | data[p + 2];
            j.width = ((int)data[p + 3] << 8) | data[p + 4];
            n = data[p + 5];
            if (j.width < 1 || j.height < 1 || n < 1 ||
                n > EOLITE_JPEG_MAX_COMPONENTS)
                goto done;
            if ((long long)j.width * j.height > EOLITE_IMAGE_MAX_PIXELS) {
                result = -ENOMEM;
                goto done;
            }
            if (segend - p < (size_t)(6 + 3 * n))
                goto done;
            j.ncomp = n;
            for (k = 0; k < n; k++) {
                eolite_jpeg_comp_t *c = &j.comp[k];

                c->id = data[p + 6 + 3 * k];
                c->h = data[p + 7 + 3 * k] >> 4;
                c->v = data[p + 7 + 3 * k] & 15;
                c->tq = data[p + 8 + 3 * k];
                if (c->h < 1 || c->h > 4 || c->v < 1 || c->v > 4 || c->tq > 3)
                    goto done;
                if (c->h > max_h) max_h = c->h;
                if (c->v > max_v) max_v = c->v;
            }
        } else if (marker >= 0xc2 && marker <= 0xcf && marker != 0xc4 &&
            marker != 0xcc) {
            /* SOF2 (progressivo), SOF3 (sem perdas), SOF5..SOF15: nao
             * suportados. O 0xc4 (DHT) e o 0xcc (DAC) caem nos ramos
             * seguintes -- o DAC e' simplesmente ignorado. */
            goto done;
        } else if (marker == 0xc4) {    /* DHT */
            while (p < segend) {
                int tc, th, count = 0, len;
                unsigned char bits[17];

                if (p + 17 > segend)
                    goto done;
                tc = data[p] >> 4;
                th = data[p] & 15;
                if (tc > 1 || th > 3)
                    goto done;
                bits[0] = 0;
                for (len = 1; len <= 16; len++) {
                    bits[len] = data[p + len];
                    count += bits[len];
                }
                p += 17;
                if (count > 256 || p + (size_t)count > segend)
                    goto done;
                if (tc == 0)
                    eolite_jpeg_build_huff(&j.dc[th], bits, data + p);
                else
                    eolite_jpeg_build_huff(&j.ac[th], bits, data + p);
                p += (size_t)count;
            }
        } else if (marker == 0xdd) {    /* DRI */
            if (segend - p < 2)
                goto done;
            j.restart_interval = ((int)data[p] << 8) | data[p + 1];
        } else if (marker == 0xda) {    /* SOS */
            int ns, scan_comp[EOLITE_JPEG_MAX_COMPONENTS];

            if (j.ncomp == 0 || j.width == 0 || j.scan_done)
                goto done;
            if (segend - p < 1)
                goto done;
            ns = data[p++];
            if (ns < 1 || ns > j.ncomp ||
                segend - p < (size_t)(ns * 2 + 3))
                goto done;
            for (k = 0; k < ns; k++) {
                int cs = data[p], tdta = data[p + 1], ci;

                p += 2;
                for (ci = 0; ci < j.ncomp; ci++)
                    if (j.comp[ci].id == cs)
                        break;
                if (ci >= j.ncomp)
                    goto done;
                j.comp[ci].dc = tdta >> 4;
                j.comp[ci].ac = tdta & 15;
                if (j.comp[ci].dc > 3 || j.comp[ci].ac > 3)
                    goto done;
                scan_comp[k] = ci;
            }
            j.pos = p + 3;              /* Ss, Se, Ah/Al */
            j.scan_done = 1;
            if (ns == 1) {
                eolite_jpeg_comp_t *c = &j.comp[scan_comp[0]];

                mcu_cols = (j.width * c->h + 8 * max_h - 1) / (8 * max_h);
                mcu_rows = (j.height * c->v + 8 * max_v - 1) / (8 * max_v);
            } else {
                mcu_cols = (j.width + 8 * max_h - 1) / (8 * max_h);
                mcu_rows = (j.height + 8 * max_v - 1) / (8 * max_v);
            }
            for (k = 0; k < j.ncomp; k++) {
                eolite_jpeg_comp_t *c = &j.comp[k];
                int bw = ns > 1 ? mcu_cols * c->h : mcu_cols;
                int bh = ns > 1 ? mcu_rows * c->v : mcu_rows;

                c->stride = bw * 8;
                c->plane = malloc((size_t)c->stride * (size_t)(bh * 8));
                if (c->plane == NULL) {
                    result = -ENOMEM;
                    goto done;
                }
                memset(c->plane, 0, (size_t)c->stride * (size_t)(bh * 8));
            }
            if (eolite_jpeg_decode_scan(&j, ns, scan_comp, mcu_cols,
                    mcu_rows) != 0)
                goto done;
            break;                      /* um so' scan: acabou */
        }
        j.pos = segend;
    }
    /* Converto para 0x00RRGGBB: 1 componente = cinzento; 3 = YCbCr. */
    if (!j.scan_done || j.ncomp < 1)
        goto done;
    pixels = malloc((size_t)j.width * (size_t)j.height * sizeof(uint32_t));
    if (pixels == NULL) {
        result = -ENOMEM;
        goto done;
    }
    {
        eolite_jpeg_comp_t *c0 = &j.comp[0];
        eolite_jpeg_comp_t *c1 = j.ncomp >= 3 ? &j.comp[1] : NULL;
        eolite_jpeg_comp_t *c2 = j.ncomp >= 3 ? &j.comp[2] : NULL;
        int x, y;

        for (y = 0; y < j.height; y++) {
            const unsigned char *row0 = c0->plane +
                (size_t)(y * c0->v / max_v) * (size_t)c0->stride;
            const unsigned char *row1 = c1 != NULL ? c1->plane +
                (size_t)(y * c1->v / max_v) * (size_t)c1->stride : NULL;
            const unsigned char *row2 = c2 != NULL ? c2->plane +
                (size_t)(y * c2->v / max_v) * (size_t)c2->stride : NULL;
            uint32_t *dst = pixels + (size_t)y * (size_t)j.width;

            for (x = 0; x < j.width; x++) {
                int yv = row0[x * c0->h / max_h];

                if (row1 != NULL && row2 != NULL) {
                    int cb = row1[x * c1->h / max_h] - 128;
                    int cr = row2[x * c2->h / max_h] - 128;
                    int r = yv + ((91881 * cr) >> 16);
                    int g = yv - ((22554 * cb + 46802 * cr) >> 16);
                    int b = yv + ((116130 * cb) >> 16);

                    if (r < 0) r = 0;
                    if (r > 255) r = 255;
                    if (g < 0) g = 0;
                    if (g > 255) g = 255;
                    if (b < 0) b = 0;
                    if (b > 255) b = 255;
                    dst[x] = ((uint32_t)r << 16) | ((uint32_t)g << 8) |
                        (uint32_t)b;
                } else {
                    dst[x] = ((uint32_t)yv << 16) | ((uint32_t)yv << 8) |
                        (uint32_t)yv;
                }
            }
        }
    }
    *out_pixels = pixels;
    *out_width = j.width;
    *out_height = j.height;
    result = 0;

done:
    eolite_jpeg_free_planes(&j);
    if (result != 0)
        free(pixels);
    return result;
}


int main(int argc, char **argv)
{
    FILE *in;
    FILE *out;
    unsigned char *buf;
    long size;
    size_t got;
    uint32_t *pixels = NULL;
    int width = 0;
    int height = 0;
    int result;
    int i;

    if (argc < 3) {
        fprintf(stderr, "uso: %s entrada.jpg saida.ppm\n", argv[0]);
        return 2;
    }
    in = fopen(argv[1], "rb");
    if (in == NULL) {
        fprintf(stderr, "nao abriu %s\n", argv[1]);
        return 2;
    }
    fseek(in, 0, SEEK_END);
    size = ftell(in);
    fseek(in, 0, SEEK_SET);
    buf = (unsigned char *)malloc((size_t)size);
    got = fread(buf, 1, (size_t)size, in);
    fclose(in);
    result = eolite_image_decode_jpeg(buf, got, &pixels, &width, &height);
    fprintf(stderr, "resultado=%d largura=%d altura=%d\n",
        result, width, height);
    if (result != 0)
        return 1;
    out = fopen(argv[2], "wb");
    if (out == NULL)
        return 2;
    fprintf(out, "P6\n%d %d\n255\n", width, height);
    for (i = 0; i < width * height; i++) {
        unsigned char rgb[3];
        rgb[0] = (unsigned char)((pixels[i] >> 16) & 0xff);
        rgb[1] = (unsigned char)((pixels[i] >> 8) & 0xff);
        rgb[2] = (unsigned char)(pixels[i] & 0xff);
        fwrite(rgb, 1, 3, out);
    }
    fclose(out);
    free(pixels);
    free(buf);
    return 0;
}
