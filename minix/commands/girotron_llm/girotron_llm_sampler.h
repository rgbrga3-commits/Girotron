/*
 * girotron_llm_sampler.h — amostragem com dinâmica gravity/spin
 *
 * "Gravity" e "Spin" são implementados como:
 *   gravity -> temperature baixa + top-p restrito (contenção/Yin)
 *   spin    -> temperature alta + top-p amplo    (exploração/Yang)
 *
 * Desrupção controlada: se a entropia da distribuição superar
 * entropy_threshold, gravity é reduzido temporariamente para abrir
 * novas representações, e depois restaurado.
 *
 * Sem dependências além de <math.h> e <stdlib.h>.
 */

#ifndef GIROTRON_LLM_SAMPLER_H
#define GIROTRON_LLM_SAMPLER_H

#include <stddef.h>
#include <math.h>

typedef struct {
    float gravity;            /* [0,1]: 1=máxima contenção             */
    float entropy_threshold;  /* entropia que aciona desrupção          */
    float disruption_gravity; /* gravity durante desrupção (< gravity)  */
    int   disruption_active;  /* estado interno                         */
} girotron_sampler_t;

static inline void girotron_sampler_init(girotron_sampler_t *s,
                                         float gravity)
{
    s->gravity            = gravity;
    s->entropy_threshold  = 2.5f;   /* nats; ajuste por modelo          */
    s->disruption_gravity = gravity * 0.3f;
    s->disruption_active  = 0;
}

/*
 * Calcula temperature e top-p a partir de gravity.
 * gravity=1  -> temperature=0.1, top_p=0.5  (contenção máxima)
 * gravity=0  -> temperature=1.5, top_p=1.0  (exploração máxima)
 */
static inline void girotron_sampler_params(const girotron_sampler_t *s,
                                           float *temperature,
                                           float *top_p)
{
    float g = s->disruption_active ? s->disruption_gravity : s->gravity;
    *temperature = 0.1f + (1.0f - g) * 1.4f;   /* [0.1, 1.5]           */
    *top_p       = 0.5f + (1.0f - g) * 0.5f;   /* [0.5, 1.0]           */
}

/*
 * Atualiza o estado de desrupção com base na entropia dos logits.
 * logits: vetor de probabilidades (já softmax), tamanho vocab_size.
 */
static inline void girotron_sampler_update(girotron_sampler_t *s,
                                           const float *probs,
                                           size_t vocab_size)
{
    float entropy = 0.0f;
    for (size_t i = 0; i < vocab_size; i++) {
        if (probs[i] > 1e-9f)
            entropy -= probs[i] * logf(probs[i]);
    }
    if (!s->disruption_active && entropy > s->entropy_threshold)
        s->disruption_active = 1;
    else if (s->disruption_active && entropy < s->entropy_threshold * 0.7f)
        s->disruption_active = 0;   /* normalização: restaura gravity   */
}

#endif /* GIROTRON_LLM_SAMPLER_H */
