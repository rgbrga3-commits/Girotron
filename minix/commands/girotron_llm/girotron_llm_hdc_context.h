/*
 * girotron_llm_hdc_context.h — três níveis de memória HDC para contexto
 *
 * Integra girotron_hdc_store (já existente e testado) com o LLM.
 * Os três níveis são três instâncias do mesmo store, com capacidades
 * e políticas de compactação diferentes:
 *
 *   working  : últimas N interações (curto prazo)
 *   episodic : eventos relevantes desta sessão
 *   semantic : heurísticas consolidadas entre sessões (persistente)
 *
 * A consulta combina os três: working tem prioridade, semantic tem
 * mais peso se working não encontrar nada próximo.
 *
 * Requer:
 *   #include <minix/girotron_hdc.h>   (ou o equivalente do projeto)
 *   girotron_hdc_store_t definido nele
 */

#ifndef GIROTRON_LLM_HDC_CONTEXT_H
#define GIROTRON_LLM_HDC_CONTEXT_H

#include <stddef.h>
#include <string.h>
#include <errno.h>

/* Ajuste conforme o header real do projeto */
#ifndef GIROTRON_HDC_MAX_TEXT
#define GIROTRON_HDC_MAX_TEXT 512
#endif

/*
 * Stub mínimo para compilar fora do MINIX.
 * No MINIX real, remova este bloco e inclua <minix/girotron_hdc.h>.
 */
#ifndef GIROTRON_HDC_STORE_DEFINED
typedef struct {
    int count;
    char path[256];
} girotron_hdc_store_t;
static inline int girotron_hdc_store_init(girotron_hdc_store_t *s,
    const char *path) { s->count=0; strncpy(s->path,path,255); return 0; }
static inline int girotron_hdc_store_learn(girotron_hdc_store_t *s,
    const char *text, size_t len) { (void)s;(void)text;(void)len; s->count++; return 0; }
static inline int girotron_hdc_store_recall(girotron_hdc_store_t *s,
    const char *query, size_t qlen, char *out, size_t outsz, int *sim) {
    (void)s;(void)query;(void)qlen;(void)out;(void)outsz;(void)sim;
    return ENOENT; }
static inline void girotron_hdc_store_destroy(girotron_hdc_store_t *s)
    { (void)s; }
#define GIROTRON_HDC_STORE_DEFINED
#endif

/* ------------------------------------------------------------------ */

#define HDC_CONTEXT_WORKING_PATH  "/var/run/girotron-hdc-working"
#define HDC_CONTEXT_EPISODIC_PATH "/var/run/girotron-hdc-episodic"
#define HDC_CONTEXT_SEMANTIC_PATH "/var/run/girotron-hdc-semantic"

typedef struct {
    girotron_hdc_store_t working;
    girotron_hdc_store_t episodic;
    girotron_hdc_store_t semantic;
    int                  ready;
} girotron_hdc_context_t;

static inline int girotron_hdc_context_init(girotron_hdc_context_t *c)
{
    c->ready = 0;
    if (girotron_hdc_store_init(&c->working,  HDC_CONTEXT_WORKING_PATH)  != 0) return -1;
    if (girotron_hdc_store_init(&c->episodic, HDC_CONTEXT_EPISODIC_PATH) != 0) return -1;
    if (girotron_hdc_store_init(&c->semantic, HDC_CONTEXT_SEMANTIC_PATH) != 0) return -1;
    c->ready = 1;
    return 0;
}

/*
 * Consulta os três níveis. Preenche ctx_out com o texto recuperado
 * mais relevante. Retorna 0 se encontrou algo, ENOENT se nenhum.
 */
static inline int girotron_hdc_context_query(girotron_hdc_context_t *c,
                                              const char *prompt,
                                              size_t plen,
                                              char *ctx_out,
                                              size_t ctx_sz)
{
    int sim_w = 0, sim_e = 0, sim_s = 0;
    char buf_w[GIROTRON_HDC_MAX_TEXT + 1] = {0};
    char buf_e[GIROTRON_HDC_MAX_TEXT + 1] = {0};
    char buf_s[GIROTRON_HDC_MAX_TEXT + 1] = {0};
    int  r_w, r_e, r_s;

    r_w = girotron_hdc_store_recall(&c->working,  prompt, plen,
                                     buf_w, sizeof buf_w, &sim_w);
    r_e = girotron_hdc_store_recall(&c->episodic, prompt, plen,
                                     buf_e, sizeof buf_e, &sim_e);
    r_s = girotron_hdc_store_recall(&c->semantic, prompt, plen,
                                     buf_s, sizeof buf_s, &sim_s);

    /* Escolhe o mais similar; working ganha em empate */
    const char *best = NULL;
    int best_sim = -1;
    if (r_w == 0 && sim_w > best_sim) { best = buf_w; best_sim = sim_w; }
    if (r_e == 0 && sim_e > best_sim) { best = buf_e; best_sim = sim_e; }
    if (r_s == 0 && sim_s > best_sim) { best = buf_s; best_sim = sim_s; }

    if (!best) return ENOENT;
    strncpy(ctx_out, best, ctx_sz - 1);
    ctx_out[ctx_sz - 1] = '\0';
    return 0;
}

/* Aprende nos três níveis com políticas diferentes */
static inline void girotron_hdc_context_learn(girotron_hdc_context_t *c,
                                               const char *text,
                                               size_t len,
                                               int is_important)
{
    girotron_hdc_store_learn(&c->working, text, len);
    if (is_important) {
        girotron_hdc_store_learn(&c->episodic, text, len);
        /* semântico só com intervenção explícita do usuário */
    }
}

static inline void girotron_hdc_context_destroy(girotron_hdc_context_t *c)
{
    girotron_hdc_store_destroy(&c->working);
    girotron_hdc_store_destroy(&c->episodic);
    girotron_hdc_store_destroy(&c->semantic);
    c->ready = 0;
}

#endif /* GIROTRON_LLM_HDC_CONTEXT_H */
