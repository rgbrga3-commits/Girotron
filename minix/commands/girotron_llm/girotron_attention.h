/*
 * girotron_attention.h — atenção com entropy_mask controlada por gravity
 *
 * Modifica o forward() do run.c (llama2.c) para amplificar a atenção
 * em posições de alta incerteza quando gravity < 1.
 *
 * Compilável com -std=gnu99 e GCC 4.5.4 (i386 MINIX).
 * Sem dependências além de <math.h>.
 *
 * Como integrar no run.c:
 *   1. Incluir este header no topo do run.c
 *   2. Substituir o bloco de atenção em forward() pela chamada a
 *      girotron_attention_forward()
 *   3. Passar gravity como parâmetro global (ver abaixo)
 *
 * Referência da atenção padrão no run.c (linha ~200):
 *   for (int t = 0; t <= pos; t++) {
 *     float score = 0.0f;
 *     for (int i = 0; i < head_size; i++)
 *       score += q[i] * k[i];         <- Q·K
 *     score /= sqrtf(head_size);       <- / sqrt(d)
 *     att[t] = score;
 *   }
 *   softmax(att, pos+1);
 *   for (int i = 0; i < head_size; i++) {
 *     float val = 0.0f;
 *     for (int t = 0; t <= pos; t++)
 *       val += att[t] * v[i];          <- weighted sum
 *     xb[i] = val;
 *   }
 */

#ifndef GIROTRON_ATTENTION_H
#define GIROTRON_ATTENTION_H

#include <math.h>
#include <stddef.h>

/* Gravity global — definido em girotron_llm_service.c e lido aqui    */
/* O run.c não precisa saber de gravity; este header faz a ponte.      */
extern float girotron_gravity;   /* [0,1]; 1 = padrão sem modificação  */

/*
 * girotron_softmax_entropy()
 * Calcula a entropia de Shannon de um vetor já passado pelo softmax.
 * Retorna H em nats, normalizado pelo máximo possível log(n).
 * Resultado em [0,1]: 0 = concentrado em um token, 1 = uniforme.
 */
static inline float girotron_softmax_entropy(const float *probs, int n)
{
    float H = 0.0f;
    for (int i = 0; i < n; i++) {
        if (probs[i] > 1e-9f)
            H -= probs[i] * logf(probs[i]);
    }
    float H_max = logf((float)n);
    return (H_max > 1e-9f) ? (H / H_max) : 0.0f;
}

/*
 * girotron_attention_forward()
 *
 * Substitui o bloco de atenção do forward() do run.c.
 * Parâmetros são os mesmos usados internamente pelo run.c:
 *
 *   q         : vetor query para a cabeça atual [head_size]
 *   k_cache   : cache de keys para todas as posições [seq_len * head_size]
 *   v_cache   : cache de values [seq_len * head_size]
 *   att       : buffer temporário de scores [seq_len]
 *   xb        : saída acumulada [head_size]
 *   pos       : posição atual (0-indexed)
 *   head_size : dimensão por cabeça de atenção
 *   kv_stride : passo entre posições no cache (normalmente head_size)
 *
 * Quando girotron_gravity == 1.0f, o resultado é IDÊNTICO ao original.
 * Quando girotron_gravity < 1.0f, posições de alta entropia recebem
 * scores amplificados antes do softmax final.
 */
static inline void girotron_attention_forward(
    const float *q,
    const float *k_cache,
    const float *v_cache,
    float       *att,
    float       *xb,
    int          pos,
    int          head_size,
    int          kv_stride)
{
    float scale = 1.0f / sqrtf((float)head_size);
    int   seq   = pos + 1;

    /* Passo 1: scores brutos Q·K / sqrt(d) */
    for (int t = 0; t < seq; t++) {
        const float *k = k_cache + t * kv_stride;
        float score = 0.0f;
        for (int i = 0; i < head_size; i++)
            score += q[i] * k[i];
        att[t] = score * scale;
    }

    /*
     * Passo 2: se gravity < 1, calcular entropy_mask
     *
     * Estratégia eficiente para i386 sem segunda passagem por softmax:
     *   - Fazer softmax temporário dos scores brutos em att[]
     *   - Calcular entropia normalizada H_norm
     *   - Calcular mask = 1 + (1 - gravity) * H_norm
     *   - Reescalar cada score: att[t] *= mask[t] mas como H_norm é
     *     escalar (entropia global da distribuição, não por posição),
     *     a máscara é aplicada como boost global nas posições mais
     *     "disputadas" (ver nota abaixo)
     *
     * Nota sobre entropy_mask por posição vs. global:
     *   A versão mais sofisticada calcularia uma entropia por posição j,
     *   medindo quão "disputada" essa posição é pelas queries de outras
     *   cabeças. Isso exige acesso ao estado de múltiplas cabeças e é
     *   inviável neste ponto do forward(). A aproximação aqui usa a
     *   entropia global da distribuição de atenção atual como proxy:
     *   alta entropia global = modelo incerto = amplificar tudo
     *   levemente para forçar foco.
     *
     *   Para a versão por posição (mais correta), ver
     *   girotron_attention_per_position() abaixo.
     */
    if (girotron_gravity >= 0.999f) {
        /* Caminho padrão: sem modificação */
        /* softmax in-place */
        float max_val = att[0];
        for (int t = 1; t < seq; t++)
            if (att[t] > max_val) max_val = att[t];
        float sum = 0.0f;
        for (int t = 0; t < seq; t++) {
            att[t] = expf(att[t] - max_val);
            sum += att[t];
        }
        for (int t = 0; t < seq; t++)
            att[t] /= sum;
    } else {
        /* Caminho com gravity: softmax + entropia + reescala */

        /* softmax temporário para medir entropia */
        float tmp[seq];   /* VLA; no MINIX usar alloca ou buffer fixo */
        float max_val = att[0];
        for (int t = 1; t < seq; t++)
            if (att[t] > max_val) max_val = att[t];
        float sum = 0.0f;
        for (int t = 0; t < seq; t++) {
            tmp[t] = expf(att[t] - max_val);
            sum += tmp[t];
        }
        for (int t = 0; t < seq; t++)
            tmp[t] /= sum;

        /* Entropia normalizada da distribuição */
        float H_norm = girotron_softmax_entropy(tmp, seq);

        /* Fator de amplificação: > 1 quando modelo está incerto */
        float boost = 1.0f + (1.0f - girotron_gravity) * H_norm;

        /*
         * Reescalar scores originais pelo boost antes do softmax final.
         * Posições com score alto ficam ainda mais altas (foco aumenta).
         * Efeito: a distribuição final é mais "peaked" (concentrada)
         * exatamente quando o modelo estava mais incerto.
         *
         * Interpretação Yin-Yang:
         *   Alta entropia (Yang/dispersão) ativa o boost (Yin/contenção),
         *   puxando a atenção de volta para os tokens mais relevantes.
         */
        for (int t = 0; t < seq; t++)
            att[t] *= boost;

        /* softmax final com scores modificados */
        max_val = att[0];
        for (int t = 1; t < seq; t++)
            if (att[t] > max_val) max_val = att[t];
        sum = 0.0f;
        for (int t = 0; t < seq; t++) {
            att[t] = expf(att[t] - max_val);
            sum += att[t];
        }
        for (int t = 0; t < seq; t++)
            att[t] /= sum;
    }

    /* Passo 3: weighted sum dos values */
    for (int i = 0; i < head_size; i++) {
        float val = 0.0f;
        for (int t = 0; t < seq; t++) {
            const float *v = v_cache + t * kv_stride;
            val += att[t] * v[i];
        }
        xb[i] = val;
    }
}

/*
 * girotron_attention_per_position()
 *
 * Versão mais sofisticada: entropy_mask por posição individual.
 * Para cada posição j, mede o quão "disputada" ela é comparando
 * sua contribuição relativa com a média.
 *
 * Esta versão é matematicamente mais correta mas mais cara: O(seq^2)
 * adicional. Para seq_len pequeno (< 512) no i386, ainda é viável.
 * Para modelos maiores, usar a versão global acima.
 *
 * Uso: substituir o bloco de entropia em girotron_attention_forward()
 * por esta função quando seq_len < 256 e profiling mostrar que
 * o custo adicional é aceitável.
 */
static inline void girotron_entropy_mask_per_position(
    const float *probs,   /* softmax(scores), tamanho seq            */
    int          seq,
    float        gravity,
    float       *mask_out /* saída: mask[j] para cada posição j      */
)
{
    /*
     * Para cada posição j, sua "entropia local" é medida como o
     * desvio do seu peso em relação à distribuição uniforme:
     *   deviation[j] = |probs[j] - 1/seq|
     *
     * Posições muito próximas de 1/seq (uniforme) têm alta incerteza
     * sobre se são relevantes. Posições muito afastadas são claramente
     * relevantes ou claramente irrelevantes.
     *
     * A máscara amplifica as posições com desvio intermediário:
     * "posições que o modelo não sabe se deve focar".
     */
    float uniform = 1.0f / (float)seq;
    float max_dev = 0.0f;

    for (int j = 0; j < seq; j++) {
        float dev = probs[j] - uniform;
        dev = dev < 0.0f ? -dev : dev;   /* abs */
        mask_out[j] = dev;
        if (dev > max_dev) max_dev = dev;
    }

    /* Normalizar e construir máscara: posições "incertas" recebem boost */
    for (int j = 0; j < seq; j++) {
        float uncertainty = (max_dev > 1e-9f) ?
                            (1.0f - mask_out[j] / max_dev) : 0.0f;
        mask_out[j] = 1.0f + (1.0f - gravity) * uncertainty;
    }
}

#endif /* GIROTRON_ATTENTION_H */
