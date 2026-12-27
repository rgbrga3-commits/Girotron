/*
 * girotron_llm_service.c — processo servidor de inferência do GiroTron
 *
 * Compilar no MINIX com:
 *   nbmake-i386 (ou cross-compile):
 *   i586-elf32-minix-gcc -std=gnu99 -O2 \
 *     girotron_llm_service.c run.c -lm \
 *     -o /service/girotron_llm
 *
 * run.c = llama2.c de Andrej Karpathy, sem modificação exceto:
 *   - remover o main() (renomear para llm_main ou compilar com
 *     -DGIROTRON_LLM_SERVICE que faz #define main llm_main_unused)
 *   - compilar com -std=gnu99
 *
 * O servidor:
 *   1. Carrega o modelo (read() em blocos, sem mmap obrigatório)
 *   2. Aguarda pedidos via socket de domínio UNIX (ou FIFO no MINIX)
 *   3. Para cada pedido: consulta HDC, monta prompt aumentado,
 *      corre inferência com gravity, devolve resposta.
 *
 * Cluster Master-Slave:
 *   - No nó MASTER: este processo coordena.
 *   - Nos nós SLAVE: este processo só executa partes do modelo
 *     quando o master delegar (protocolo simples por TCP/IP ou
 *     IPC MINIX, ver girotron_llm_cluster.h a implementar depois).
 *   - Para o protótipo, rodar só no master é suficiente.
 */

#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "girotron_llm.h"
#include "girotron_llm_sampler.h"
#include "girotron_llm_hdc_context.h"

/* ------------------------------------------------------------------ */
/* Interface com o run.c do llama2.c                                   */
/* Estas declarações têm de bater com o run.c real.                    */
/* ------------------------------------------------------------------ */

/* Tipos opacos — definidos em run.c */
typedef struct Transformer Transformer;
typedef struct Tokenizer   Tokenizer;
typedef struct Sampler     Sampler_llama2;

/* Funções exportadas pelo run.c */
extern void  build_transformer(Transformer *t, char *checkpoint_path);
extern void  free_transformer(Transformer *t);
extern void  build_tokenizer(Tokenizer *t, char *tokenizer_path, int vocab_size);
extern void  free_tokenizer(Tokenizer *t);
extern void  build_sampler(Sampler_llama2 *s, int vocab_size,
                            float temperature, float topp,
                            unsigned long long rng_seed);
extern void  free_sampler(Sampler_llama2 *s);
extern float *forward(Transformer *t, int token, int pos);
extern int   sample(Sampler_llama2 *s, float *logits);
extern char *decode(Tokenizer *t, int prev_token, int token);
extern int   encode(Tokenizer *t, char *text, int8_t bos, int8_t eos,
                    int *tokens, int *n_tokens);
extern int   str_lookup(char *str, Tokenizer *t);

/* Acesso às configurações do modelo */
typedef struct {
    int   dim, hidden_dim, n_layers, n_heads, n_kv_heads, vocab_size, seq_len;
} Config_llama2;
extern Config_llama2 *transformer_config(Transformer *t);

/* ------------------------------------------------------------------ */
/* Estado global do serviço                                            */
/* ------------------------------------------------------------------ */

static Transformer        g_transformer;
static Tokenizer          g_tokenizer;
static girotron_hdc_context_t g_hdc;
static int                g_ready = 0;

/* ------------------------------------------------------------------ */
/* Comunicação por FIFO (compatível com MINIX sem UNIX sockets)        */
/* ------------------------------------------------------------------ */

#define FIFO_REQ  "/var/run/girotron-llm-req"
#define FIFO_RESP "/var/run/girotron-llm-resp"

static int open_fifos(int *fd_req, int *fd_resp)
{
    mkfifo(FIFO_REQ,  0600);
    mkfifo(FIFO_RESP, 0600);
    *fd_req  = open(FIFO_REQ,  O_RDONLY | O_NONBLOCK);
    *fd_resp = open(FIFO_RESP, O_WRONLY | O_NONBLOCK);
    if (*fd_req < 0 || *fd_resp < 0) return -1;
    return 0;
}

/* ------------------------------------------------------------------ */
/* Inferência com gravity                                               */
/* ------------------------------------------------------------------ */

static int run_inference(const girotron_llm_request_t *req,
                         girotron_llm_response_t      *resp)
{
    if (!g_ready) { resp->status = EAGAIN; return -1; }

    Config_llama2 *cfg = transformer_config(&g_transformer);
    float gravity = gravity_from_u16(req->gravity_u16);

    /* 1. Consultar HDC para enriquecer o prompt */
    char hdc_ctx[GIROTRON_HDC_MAX_TEXT + 1] = {0};
    char augmented[GIROTRON_LLM_MAX_PROMPT * 2] = {0};
    int  found_ctx = girotron_hdc_context_query(&g_hdc,
                        req->prompt, req->prompt_len,
                        hdc_ctx, sizeof hdc_ctx);
    if (found_ctx == 0) {
        snprintf(augmented, sizeof augmented,
                 "[contexto: %s]\n%s", hdc_ctx, req->prompt);
    } else {
        strncpy(augmented, req->prompt, sizeof augmented - 1);
    }

    /* 2. Tokenizar */
    int tokens[512];
    int n_tokens = 0;
    encode(&g_tokenizer, augmented, 1, 0, tokens, &n_tokens);
    if (n_tokens <= 0) { resp->status = EINVAL; return -1; }

    /* 3. Inicializar sampler com gravity */
    girotron_sampler_t gsampler;
    girotron_sampler_init(&gsampler, gravity);
    float temperature, top_p;
    girotron_sampler_params(&gsampler, &temperature, &top_p);

    Sampler_llama2 llm_sampler;
    build_sampler(&llm_sampler, cfg->vocab_size, temperature, top_p, 42ULL);

    /* 4. Loop de geração */
    int   out_text_len = 0;
    int   prev_token   = 1;   /* BOS */
    int   pos          = 0;
    int   max_tokens   = req->max_tokens > 0 ?
                         req->max_tokens : GIROTRON_LLM_MAX_TOKEN;

    resp->text[0]     = '\0';
    resp->tokens_generated = 0;

    /* Prefill */
    for (int i = 0; i < n_tokens - 1; i++) {
        forward(&g_transformer, tokens[i], pos++);
    }
    int next = tokens[n_tokens - 1];

    for (int step = 0; step < max_tokens; step++) {
        float *logits = forward(&g_transformer, next, pos++);

        /* Atualizar estado de desrupção com softmax aproximado */
        girotron_sampler_update(&gsampler, logits, (size_t)cfg->vocab_size);
        girotron_sampler_params(&gsampler, &temperature, &top_p);
        /* Re-escalar sampler se gravity mudou por desrupção */
        llm_sampler.temperature = temperature;
        llm_sampler.topp        = top_p;

        int token = sample(&llm_sampler, logits);
        if (token == 1 || token == 2) break;   /* BOS/EOS */

        char *piece = decode(&g_tokenizer, prev_token, token);
        if (piece && out_text_len + (int)strlen(piece) < GIROTRON_LLM_MAX_TEXT - 1) {
            strcat(resp->text, piece);
            out_text_len += (int)strlen(piece);
        }
        prev_token = next;
        next       = token;
        resp->tokens_generated++;
    }

    /* 5. Aprender a troca no HDC working */
    girotron_hdc_context_learn(&g_hdc, req->prompt, req->prompt_len, 0);

    free_sampler(&llm_sampler);
    resp->status   = 0;
    resp->text_len = (uint16_t)out_text_len;
    return 0;
}

/* ------------------------------------------------------------------ */
/* main                                                                 */
/* ------------------------------------------------------------------ */

int main(int argc, char *argv[])
{
    if (argc < 3) {
        fprintf(stderr, "uso: girotron_llm <modelo.bin> <tokenizer.bin>\n");
        return 1;
    }

    build_transformer(&g_transformer, argv[1]);
    build_tokenizer(&g_tokenizer, argv[2],
                    transformer_config(&g_transformer)->vocab_size);
    girotron_hdc_context_init(&g_hdc);
    g_ready = 1;

    /* Publicar endpoint */
    int fd = open(GIROTRON_LLM_ENDPOINT, O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (fd >= 0) { write(fd, "ready\n", 6); close(fd); }

    int fd_req, fd_resp;
    if (open_fifos(&fd_req, &fd_resp) < 0) {
        perror("open_fifos");
        return 1;
    }

    fprintf(stderr, "GiroTron LLM: pronto\n");

    girotron_llm_request_t  req;
    girotron_llm_response_t resp;

    for (;;) {
        ssize_t n = read(fd_req, &req, sizeof req);
        if (n <= 0) { usleep(50000); continue; }   /* 50 ms de espera */

        memset(&resp, 0, sizeof resp);
        if (req.type == GIROTRON_LLM_REQ_SHUTDOWN) break;
        if (req.type == GIROTRON_LLM_REQ_GENERATE) run_inference(&req, &resp);
        else resp.status = EINVAL;

        write(fd_resp, &resp, sizeof resp);
    }

    free_transformer(&g_transformer);
    free_tokenizer(&g_tokenizer);
    girotron_hdc_context_destroy(&g_hdc);
    unlink(GIROTRON_LLM_ENDPOINT);
    unlink(FIFO_REQ);
    unlink(FIFO_RESP);
    return 0;
}
