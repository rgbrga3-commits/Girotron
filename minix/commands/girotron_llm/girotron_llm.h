/*
 * girotron_llm.h — interface do subsistema de inferência do GiroTron
 *
 * Compilável com -std=gnu99 e GCC 4.5.4 (i386 MINIX).
 * Sem C++, sem pthreads, sem mmap obrigatório.
 *
 * Arquitetura:
 *   girotron_llm_service  — processo servidor (fork do rc.local)
 *   girotron_llm_client   — biblioteca usada pelo desktop e pelo chat
 *   girotron_hdc_store    — memória vetorial existente (3 níveis)
 *
 * Dinâmica de amostragem:
 *   gravity  ∈ [0,1]: 0 = máxima exploração, 1 = máxima contenção
 *   Implementada como ajuste de temperature e top-p.
 */

#ifndef GIROTRON_LLM_H
#define GIROTRON_LLM_H

#include <stdint.h>
#include <stddef.h>

/* ------------------------------------------------------------------ */
/* Protocolo IPC (mensagem de tamanho fixo, estilo girotron_hdc)       */
/* ------------------------------------------------------------------ */

#define GIROTRON_LLM_ENDPOINT   "/var/run/girotron-llm.endpoint"
#define GIROTRON_LLM_MAX_PROMPT  512
#define GIROTRON_LLM_MAX_TOKEN   256   /* tokens de saída por chamada */
#define GIROTRON_LLM_MAX_TEXT   2048   /* bytes de resposta em texto   */

/* Tipos de pedido */
#define GIROTRON_LLM_REQ_GENERATE  1   /* prompt -> tokens             */
#define GIROTRON_LLM_REQ_STATUS    2   /* estado do serviço            */
#define GIROTRON_LLM_REQ_SHUTDOWN  3

/* gravity: float serializado como uint16 (0..65535 -> 0.0..1.0) */
typedef struct {
    uint8_t  type;                          /* GIROTRON_LLM_REQ_*       */
    uint16_t gravity_u16;                   /* 0=explorar, 65535=reter  */
    uint16_t max_tokens;                    /* limite de tokens gerados */
    uint16_t prompt_len;
    char     prompt[GIROTRON_LLM_MAX_PROMPT];
} girotron_llm_request_t;                   /* <= 522 bytes             */

typedef struct {
    int      status;                        /* 0=ok, errno em erro      */
    uint16_t tokens_generated;
    uint16_t text_len;
    char     text[GIROTRON_LLM_MAX_TEXT];
} girotron_llm_response_t;

/* ------------------------------------------------------------------ */
/* API do cliente                                                       */
/* ------------------------------------------------------------------ */

/* Retorna 0 e preenche resp, ou errno. */
int girotron_llm_query(const girotron_llm_request_t *req,
                       girotron_llm_response_t      *resp);

/* Converte gravity float <-> uint16 */
static inline uint16_t gravity_to_u16(float g) {
    if (g <= 0.0f) return 0;
    if (g >= 1.0f) return 65535;
    return (uint16_t)(g * 65535.0f);
}
static inline float gravity_from_u16(uint16_t u) {
    return (float)u / 65535.0f;
}

#endif /* GIROTRON_LLM_H */
