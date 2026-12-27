/*
 * girotron_llm_main.c — utilitario binario do GiroTron para o llama2 (llama2.c)
 *
 * Este e' o "desmembramento": a inferencia NAO vive dentro do desktop.c. E' um
 * processo/utilitario independente (estilo KolibriOS) lancado a parte:
 *
 *   girotron_llm serve <modelo.bin> <tokenizer.bin>   servico (FIFO)
 *   girotron_llm ask <gravity 0..1> <prompt>          cliente do servico
 *   girotron_llm status                               sonda de vida
 *
 * As camadas (atencao/servico/amostrador/HDC) veem dos ficheiros da pasta
 * "UP de IA no girotron"; o run.c (llama2.c) e' incluido aqui e o seu main
 * fica inativo (llm_main_unused).
 */
#define _POSIX_C_SOURCE 200809L

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <unistd.h>
#include <fcntl.h>
#include <dirent.h>
#include <time.h>
#include <sys/stat.h>
#include <sys/types.h>

#include "girotron_llm.h"
#include "girotron_llm_sampler.h"
#include "girotron_llm_hdc_context.h"
#ifdef GIROTRON_LLM_FAT
#include "girotron_fat.h"
#endif

/* run.c traz Config/Transformer/Tokenizer/Sampler + forward() com a camada de
 * atencao do GiroTron e rebaixa o seu main para llm_main_unused. */
#define GIROTRON_LLM_SERVICE 1
#include "run.c"

/* Definicao da camada gravity (externa em girotron_attention.h). */
float girotron_gravity = 1.0f;

#define FIFO_REQ  "/var/run/girotron-llm-req"
#define FIFO_RESP "/var/run/girotron-llm-resp"

static Transformer             g_transformer;
static Tokenizer               g_tokenizer;
static girotron_hdc_context_t  g_hdc;
static int                     g_ready = 0;

static int read_full(int fd, void *buf, size_t n)
{
    char *p = (char *)buf;
    size_t got = 0;
    while (got < n) {
        ssize_t r = read(fd, p + got, n - got);
        if (r <= 0) return -1;
        got += (size_t)r;
    }
    return 0;
}

static int write_full(int fd, const void *buf, size_t n)
{
    const char *p = (const char *)buf;
    size_t put = 0;
    while (put < n) {
        ssize_t w = write(fd, p + put, n - put);
        if (w <= 0) return -1;
        put += (size_t)w;
    }
    return 0;
}

/* ---------------------------------------------------------------- */
/* RAG local (HDC): hipervetores de 1024 bits por registo. Carrega o  */
/* registo de arranque, a sonda (clipboard) e o texto da pagina       */
/* inicial; em cada pergunta faz uma busca vetorial e injeta o melhor */
/* contexto no prompt (antes da geracao).                             */
/* ---------------------------------------------------------------- */
#define RAG_MAX_RECORDS 48
#define RAG_WORDS 32
#define RAG_TEXT_MAX 512

static char rag_text[RAG_MAX_RECORDS][RAG_TEXT_MAX];
static uint32_t rag_vec[RAG_MAX_RECORDS][RAG_WORDS];
static int rag_count;

static uint32_t rag_hash(const char *s, int n)
{
    uint32_t h = 2166136261u;
    int i;
    for (i = 0; i < n; i++) { h ^= (unsigned char)s[i]; h *= 16777619u; }
    return h ? h : 1u;
}

static void rag_token_vec(const char *s, int n, uint32_t *vec)
{
    uint32_t x = rag_hash(s, n);
    int i;
    for (i = 0; i < RAG_WORDS; i++) {
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        vec[i] = x;
    }
}

static int rag_is_tok(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
           (c >= '0' && c <= '9');
}

static void rag_text_vec(const char *text, uint32_t *vec)
{
    int i, start = -1;
    for (i = 0; i < RAG_WORDS; i++) vec[i] = 0;
    for (i = 0; ; i++) {
        int end = (text[i] == '\0');
        if (!end && rag_is_tok(text[i])) {
            if (start < 0) start = i;
            continue;
        }
        if (start >= 0) {
            uint32_t tmp[RAG_WORDS];
            int w;
            rag_token_vec(text + start, i - start, tmp);
            for (w = 0; w < RAG_WORDS; w++) vec[w] |= tmp[w];
            start = -1;
        }
        if (end) break;
    }
}

static int rag_similarity(const uint32_t *a, const uint32_t *b)
{
    int i, diff = 0;
    for (i = 0; i < RAG_WORDS; i++) {
        uint32_t x = a[i] ^ b[i];
        while (x) { diff += (int)(x & 1u); x >>= 1; }
    }
    return RAG_WORDS * 32 - diff;   /* 0..1024, maior = mais parecido */
}

static void rag_add(const char *text)
{
    size_t n;
    if (rag_count >= RAG_MAX_RECORDS) return;
    n = strlen(text);
    if (n < 8) return;
    if (n >= RAG_TEXT_MAX) n = RAG_TEXT_MAX - 1;
    memcpy(rag_text[rag_count], text, n);
    rag_text[rag_count][n] = '\0';
    rag_text_vec(rag_text[rag_count], rag_vec[rag_count]);
    rag_count++;
}

static void rag_load_file(const char *path)
{
    FILE *f = fopen(path, "r");
    char line[RAG_TEXT_MAX];
    if (f == NULL) return;
    while (fgets(line, sizeof line, f) != NULL) rag_add(line);
    fclose(f);
}

static void rag_load_all(void)
{
    static const char *home =
        "GiroTron desktop: dock de letras G A E M P; "
        "HDC busca vetorial; DOCS arquivos de texto; "
        "TERM console; DISK persistencia HDC.";
    rag_count = 0;
    rag_add(home);
    rag_load_file("/var/run/girotron-boot.log");
    rag_load_file("/var/run/girotron-clipboard.txt");
}

static int rag_query(const char *prompt, char *out, size_t outsz)
{
    uint32_t q[RAG_WORDS];
    int i, best = -1, best_sim = 0;
    if (rag_count <= 0) return -1;
    rag_text_vec(prompt, q);
    for (i = 0; i < rag_count; i++) {
        int sim = rag_similarity(q, rag_vec[i]);
        if (sim > best_sim) { best_sim = sim; best = i; }
    }
    if (best < 0 || best_sim < 560)   /* limiar ~55% */
        return -1;
    snprintf(out, outsz, "%s", rag_text[best]);
    return 0;
}

static int run_inference(const girotron_llm_request_t *req,
                         girotron_llm_response_t      *resp)
{
    Config *cfg;
    float   gravity;
    char    hdc_ctx[GIROTRON_HDC_MAX_TEXT + 1];
    char    augmented[GIROTRON_LLM_MAX_PROMPT * 2];
    int     tokens[512];
    int     n_tokens = 0;
    int     i, step, pos, prev_token, next, max_tokens, out_text_len;
    float   temperature, top_p;
    girotron_sampler_t gsampler;
    Sampler llm_sampler;

    if (!g_ready) { resp->status = EAGAIN; return -1; }

    cfg = &g_transformer.config;
    gravity = gravity_from_u16(req->gravity_u16);
    girotron_gravity = gravity;

    /* 1. Consultar HDC para enriquecer o prompt. */
    memset(hdc_ctx, 0, sizeof hdc_ctx);
    memset(augmented, 0, sizeof augmented);
    if (girotron_hdc_context_query(&g_hdc, req->prompt, req->prompt_len,
            hdc_ctx, sizeof hdc_ctx) == 0)
        snprintf(augmented, sizeof augmented, "[contexto: %s]\n%s",
            hdc_ctx, req->prompt);
    else {
        char rag[GIROTRON_HDC_MAX_TEXT + 1];
        if (rag_query(req->prompt, rag, sizeof rag) == 0)
            snprintf(augmented, sizeof augmented, "[HDC: %s]%s",
                rag, req->prompt);
        else
            strncpy(augmented, req->prompt, sizeof augmented - 1);
    }

    /* 2. Tokenizar. */
    encode(&g_tokenizer, augmented, 1, 0, tokens, &n_tokens);
    if (n_tokens <= 0) { resp->status = EINVAL; return -1; }

    /* 3. Amostrador: recomendacao oficial -t 1.00 e -p 0.9. */
    girotron_sampler_init(&gsampler, gravity);
    temperature = 1.0f;
    top_p = 0.9f;
    build_sampler(&llm_sampler, cfg->vocab_size, temperature, top_p, 42ULL);

    /* 4. Loop de geracao. */
    resp->text[0] = '\0';
    resp->tokens_generated = 0;
    resp->text_len = 0;
    out_text_len = 0;
    prev_token = 1;   /* BOS */
    pos = 0;
    max_tokens = req->max_tokens > 0 ? req->max_tokens : GIROTRON_LLM_MAX_TOKEN;

    for (i = 0; i < n_tokens - 1; i++)
        (void)forward(&g_transformer, tokens[i], pos++);
    next = tokens[n_tokens - 1];

    for (step = 0; step < max_tokens; step++) {
        float *logits = forward(&g_transformer, next, pos++);
        int token;
        char *piece;

        /* -t 1.00 e -p 0.9 (um de cada vez); gravity fica so' informativo. */
        girotron_sampler_update(&gsampler, logits, (size_t)cfg->vocab_size);
        llm_sampler.temperature = 1.0f;
        llm_sampler.topp = 0.9f;

        token = sample(&llm_sampler, logits);
        if (token == 1 || token == 2) break;   /* BOS/EOS */

        piece = decode(&g_tokenizer, prev_token, token);
        if (piece != NULL) {
            int plen = (int)strlen(piece);
            if (out_text_len + plen < GIROTRON_LLM_MAX_TEXT - 1) {
                memcpy(resp->text + out_text_len, piece, plen);
                out_text_len += plen;
                resp->text[out_text_len] = '\0';
            }
        }
        prev_token = next;
        next = token;
        resp->tokens_generated++;
    }

    girotron_hdc_context_learn(&g_hdc, req->prompt, req->prompt_len, 0);
    free_sampler(&llm_sampler);
    resp->status = 0;
    resp->text_len = (uint16_t)out_text_len;
    return 0;
}

static int serve(const char *model_path, const char *tokenizer_path)
{
    int fd;

    build_transformer(&g_transformer, (char *)model_path);
    build_tokenizer(&g_tokenizer, (char *)tokenizer_path,
        g_transformer.config.vocab_size);
    rag_load_all();
    girotron_hdc_context_init(&g_hdc);
    g_ready = 1;

    mkfifo(FIFO_REQ, 0600);
    mkfifo(FIFO_RESP, 0600);

    fd = open(GIROTRON_LLM_ENDPOINT, O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (fd >= 0) { (void)write_full(fd, "ready\n", 6); close(fd); }

    fprintf(stderr, "girotron_llm: pronto (modelo %s)\n", model_path);

    for (;;) {
        girotron_llm_request_t  req;
        girotron_llm_response_t resp;
        int fd_req = open(FIFO_REQ, O_RDONLY);
        int fd_resp;

        if (fd_req < 0) {
            struct timespec ts = { 0, 100000000L };   /* 100 ms */
            (void)nanosleep(&ts, NULL);
            continue;
        }
        if (read_full(fd_req, &req, sizeof req) != 0) { close(fd_req); continue; }
        close(fd_req);

        if (req.type == GIROTRON_LLM_REQ_SHUTDOWN) break;
        memset(&resp, 0, sizeof resp);
        if (req.type == GIROTRON_LLM_REQ_GENERATE)
            run_inference(&req, &resp);
        else
            resp.status = EINVAL;

        fd_resp = open(FIFO_RESP, O_WRONLY);
        if (fd_resp >= 0) {
            (void)write_full(fd_resp, &resp, sizeof resp);
            close(fd_resp);
        }
    }

    free_transformer(&g_transformer);
    free_tokenizer(&g_tokenizer);
    girotron_hdc_context_destroy(&g_hdc);
    unlink(GIROTRON_LLM_ENDPOINT);
    unlink(FIFO_REQ);
    unlink(FIFO_RESP);
    return 0;
}

static int ask(float gravity, const char *prompt)
{
    girotron_llm_request_t  req;
    girotron_llm_response_t resp;
    int rc;

    memset(&req, 0, sizeof req);
    req.type = GIROTRON_LLM_REQ_GENERATE;
    req.gravity_u16 = gravity_to_u16(gravity);
    req.max_tokens = GIROTRON_LLM_MAX_TOKEN;
    req.prompt_len = (uint16_t)strlen(prompt);
    if (req.prompt_len > GIROTRON_LLM_MAX_PROMPT)
        req.prompt_len = GIROTRON_LLM_MAX_PROMPT;
    memcpy(req.prompt, prompt, req.prompt_len);

    memset(&resp, 0, sizeof resp);
    rc = girotron_llm_query(&req, &resp);
    if (rc != 0) {
        fprintf(stderr, "girotron_llm: erro %d\n", rc);
        return rc;
    }
    printf("%s\n", resp.text);
    return 0;
}

#ifdef GIROTRON_LLM_FAT
/* ------------------------------------------------------------------ */
/* Leitura dos ficheiros REAIS do llama2 a partir de uma particao FAT  */
/* (biblioteca girotron_fat, a mesma do Eolita). O modelo e' copiado    */
/* para /tmp (RAM-disk do MINIX) e o run.c le-o de la'.                */
/* ------------------------------------------------------------------ */

static const char *g_fat_cands[] = {
    "/dev/c0d1p0", "/dev/c0d1p1", "/dev/c0d1p2", "/dev/c0d1p3", "/dev/c0d1",
    "/dev/c0d2p0", "/dev/c0d2p1", "/dev/c0d2p2", "/dev/c0d2p3", "/dev/c0d2",
    "/dev/c0d0p0", "/dev/c0d0p1", "/dev/c0d0p2", "/dev/c0d0p3", NULL
};

static int fat_copy(int fd, const char *name, const char *out)
{
    gfat_t fs;
    gfat_dirent_t entry;
    char buf[65536];
    uint64_t off = 0;
    int outfd;

    if (gfat_mount(&fs, fd, 0, 0) != 0) return -1;
    if (gfat_lookup(&fs, GFAT_ROOT, name, &entry) != 0 ||
        (entry.attr & GFAT_ATTR_DIRECTORY)) { gfat_unmount(&fs); return -1; }

    outfd = open(out, O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (outfd < 0) { gfat_unmount(&fs); return -1; }

    while (off < entry.size) {
        uint32_t chunk = (uint32_t)(entry.size - off);
        int n;
        if (chunk > (uint32_t)sizeof buf) chunk = (uint32_t)sizeof buf;
        n = gfat_read(&fs, &entry, off, buf, chunk);
        if (n <= 0) { close(outfd); gfat_unmount(&fs); return -1; }
        if (write_full(outfd, buf, (size_t)n) != 0) {
            close(outfd); gfat_unmount(&fs); return -1;
        }
        off += (uint64_t)n;
        /* Pausa curta por bloco: o VFS do MINIX e' servidor unico; sem isto a
         * copia de 58 MB monopolizava o VFS e prendia teclado/rato. */
        { struct timespec ts = { 0, 20000000L }; (void)nanosleep(&ts, NULL); }
    }
    fsync(outfd);
    close(outfd);
    gfat_unmount(&fs);
    return 0;
}

/* Ordem de dispositivos a tentar: o indicado explicitamente primeiro; se nao
 * houver, a lista por omissao (particoes do 2.o disco, depois o 1.o). */
static const char *fat_device_at(const char *device, int index)
{
    if (device != NULL) return index == 0 ? device : NULL;
    return g_fat_cands[index];
}

static int try_fat_device(const char *dev, const char *model, const char *tokenizer)
{
    int fd = open(dev, O_RDONLY);
    gfat_t fs;
    gfat_dirent_t probe;

    if (fd < 0) {
        fprintf(stderr, "girotron_llm: %s open erro %d\n", dev, errno);
        return -1;
    }
    if (gfat_mount(&fs, fd, 0, 0) != 0) {
        fprintf(stderr, "girotron_llm: %s mount falhou\n", dev);
        close(fd);
        return -1;
    }
    if (gfat_lookup(&fs, GFAT_ROOT, "TinyChat15M.bin", &probe) != 0) {
        fprintf(stderr, "girotron_llm: %s sem TinyChat15M.bin\n", dev);
        gfat_unmount(&fs);
        close(fd);
        return -1;
    }
    gfat_unmount(&fs);
    if (fat_copy(fd, "TinyChat15M.bin", model) != 0 ||
        fat_copy(fd, "tokenizer.bin", tokenizer) != 0) {
        close(fd);
        return -1;
    }
    close(fd);
    fprintf(stderr, "girotron_llm: modelo carregado de %s\n", dev);
    return 0;
}

/* Tokenizer embutido na imagem (o modelo escolhe-se no mini-gestor). */
#define GIROTRON_LLM_TOKENIZER "/usr/bin/tokenizer.bin"

static int try_fat_model(const char *dev, const char *model_name,
                         const char *model_out)
{
    int fd = open(dev, O_RDONLY);
    if (fd < 0) return -1;
    if (fat_copy(fd, model_name, model_out) != 0) { close(fd); return -1; }
    close(fd);
    return 0;
}

static int serve_fat(const char *device, const char *model_name)
{
    int i;
    struct stat st;
    const char *tok = GIROTRON_LLM_TOKENIZER;
    const char *name = (model_name != NULL && model_name[0] != '\0') ?
        model_name : "TinyChat15M.bin";

    char local[192];

    /* Modelo embutido na RAM-root (memory): usado directamente, sem
     * copia para /tmp nem leitura da FAT. E o caminho por omissao. */
    snprintf(local, sizeof local, "/usr/bin/%s", name);
    if (stat(local, &st) == 0 && S_ISREG(st.st_mode)) {
        if (stat(tok, &st) != 0)
            tok = "/tmp/girotron-llm/tokenizer.bin";
        fprintf(stderr,
            "girotron_llm: modelo embutido %s (tokenizer %s)\n",
            local, tok);
        return serve(local, (char *)tok);
    }

    mkdir("/tmp/girotron-llm", 0700);
    if (stat(tok, &st) != 0)
        tok = "/tmp/girotron-llm/tokenizer.bin";
    for (i = 0; fat_device_at(device, i) != NULL; i++) {
        if (try_fat_model(fat_device_at(device, i), name,
                "/tmp/girotron-llm/TinyChat15M.bin") == 0) {
            fprintf(stderr, "girotron_llm: modelo %s de %s, tokenizer %s\n",
                name, fat_device_at(device, i), tok);
            return serve("/tmp/girotron-llm/TinyChat15M.bin", (char *)tok);
        }
    }
    fprintf(stderr, "girotron_llm: nenhuma FAT com %s\n", name);
    return 1;
}

/* Grava a resposta num ficheiro da FAT do modelo (para recolha no host). */
static int fat_write_text(const char *device, const char *name,
                          const void *text, uint32_t length)
{
    int i;
    for (i = 0; fat_device_at(device, i) != NULL; i++) {
        const char *dev = fat_device_at(device, i);
        gfat_t fs;
        gfat_dirent_t probe, entry;
        int fd = open(dev, O_RDWR);
        if (fd < 0) continue;
        if (gfat_mount(&fs, fd, 1, 0) != 0) { close(fd); continue; }
        if (gfat_lookup(&fs, GFAT_ROOT, "tokenizer.bin", &probe) == 0) {
            gfat_remove(&fs, GFAT_ROOT, name);
            if (gfat_create(&fs, GFAT_ROOT, name, 0, &entry) == 0 && length > 0)
                (void)gfat_write(&fs, &entry, 0, text, length);
            gfat_unmount(&fs);
            close(fd);
            return 0;
        }
        gfat_unmount(&fs);
        close(fd);
    }
    return -1;
}
/* Coloca o processo em segundo plano (servico com endpoint), estilo OS. */
static int daemonize_with(const char *logpath)
{
    pid_t pid = fork();
    int fd;
    if (pid < 0) return -1;
    if (pid > 0) return 0;          /* progenitor: volta logo */
    setsid();
    fd = open(logpath, O_CREAT | O_WRONLY | O_TRUNC, 0600);
    if (fd >= 0) {
        (void)dup2(fd, 1);
        (void)dup2(fd, 2);
        if (fd > 2) close(fd);
    }
    fd = open("/dev/null", O_RDONLY);
    if (fd >= 0) { (void)dup2(fd, 0); if (fd > 0) close(fd); }
    return 1;                        /* filho: continua (1 = daemon) */
}

/* Carrega o modelo de uma particao FAT para /tmp/girotron-llm (HD -> llama2). */
static int load_model_from_fat(const char *device)
{
    int i;
    mkdir("/tmp/girotron-llm", 0700);
    for (i = 0; fat_device_at(device, i) != NULL; i++) {
        if (try_fat_model(fat_device_at(device, i), "TinyChat15M.bin",
                "/tmp/girotron-llm/TinyChat15M.bin") == 0) {
            printf("modelo carregado de %s para /tmp/girotron-llm "
                   "(tokenizer embutido: %s)\n",
                fat_device_at(device, i), GIROTRON_LLM_TOKENIZER);
            return 0;
        }
    }
    fprintf(stderr, "girotron_llm: nenhuma FAT com TinyChat15M.bin\n");
    return 1;
}

/* Gestor de ficheiros: lista um volume FAT (dev) ou uma pasta MINIX (path). */
static int fm_ls(const char *target, const char *subpath)
{
    struct stat st;

    if (target == NULL) {
        fprintf(stderr, "uso: girotron_llm ls <pasta-minix|dispositivo-fat> [subpasta]\n");
        return 2;
    }
    if (stat(target, &st) == 0 && S_ISDIR(st.st_mode)) {
        char full[1024];
        DIR *d;
        struct dirent *ent;
        if (subpath != NULL && subpath[0] != '\0')
            snprintf(full, sizeof full, "%s/%s", target, subpath);
        else
            snprintf(full, sizeof full, "%s", target);
        d = opendir(full);
        if (d == NULL) { fprintf(stderr, "opendir %s: erro %d\n", full, errno); return 1; }
        while ((ent = readdir(d)) != NULL) {
            char entry_path[1280];
            struct stat est;
            snprintf(entry_path, sizeof entry_path, "%s/%s", full, ent->d_name);
            if (stat(entry_path, &est) == 0 && S_ISDIR(est.st_mode))
                printf("  <dir>  %s\n", ent->d_name);
            else
                printf("  <file>  %s\n", ent->d_name);
        }
        closedir(d);
        return 0;
    } else {
        int i;
        for (i = 0; fat_device_at(target, i) != NULL; i++) {
            const char *dev = fat_device_at(target, i);
            int fd = open(dev, O_RDONLY);
            gfat_t fs;
            gfat_dir_t dir;
            gfat_dirent_t e;
            uint32_t start = GFAT_ROOT;
            int r;
            if (fd < 0) continue;
            if (gfat_mount(&fs, fd, 0, 0) != 0) { close(fd); continue; }
            if (subpath != NULL && subpath[0] != '\0') {
                if (gfat_lookup(&fs, GFAT_ROOT, subpath, &e) == 0 &&
                    (e.attr & GFAT_ATTR_DIRECTORY))
                    start = e.first_cluster;
            }
            printf("== %s ==\n", dev);
            if (gfat_dir_open(&fs, start, &dir) == 0) {
                while ((r = gfat_dir_next(&dir, &e)) > 0) {
                    if (e.attr & GFAT_ATTR_DIRECTORY)
                        printf("  <dir>  %s\n", e.name);
                    else
                        printf("  %8lu  %s\n",
                               (unsigned long)e.size, e.name);
                }
            }
            gfat_unmount(&fs);
            close(fd);
            return 0;
        }
        fprintf(stderr, "gestor: nenhum volume FAT em %s\n", target);
        return 1;
    }
}

/* ask-file <gravity> <n> <ficheiro-prompt> <ficheiro-resposta>
 * Consulta o servico e escreve a resposta num ficheiro (usado pela janela de
 * chat do desktop, que le o ficheiro sem bloquear o ciclo principal). */
static int ask_file(const char *g, const char *n, const char *prompt_path,
                    const char *reply_path)
{
    girotron_llm_request_t req;
    girotron_llm_response_t resp;
    char prompt[GIROTRON_LLM_MAX_PROMPT + 1];
    FILE *pf;
    size_t got;
    int rc, out;

    pf = fopen(prompt_path, "r");
    if (pf == NULL) return 1;
    got = fread(prompt, 1, GIROTRON_LLM_MAX_PROMPT, pf);
    fclose(pf);
    prompt[got] = '\0';

    memset(&req, 0, sizeof req);
    req.type = GIROTRON_LLM_REQ_GENERATE;
    req.gravity_u16 = gravity_to_u16((float)atof(g));
    req.max_tokens = (uint16_t)(atoi(n) > 0 ? atoi(n) : 128);
    req.prompt_len = (uint16_t)got;
    memcpy(req.prompt, prompt, got);

    memset(&resp, 0, sizeof resp);
    {
        /* Espera pelo servico (pode estar a carregar o modelo de 58 MB). */
        int waited;
        for (waited = 0; waited < 180; waited++) {
            if (access(GIROTRON_LLM_ENDPOINT, F_OK) == 0)
                break;
            sleep(1);
        }
    }
    rc = girotron_llm_query(&req, &resp);

    out = open(reply_path, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    if (out >= 0) {
        if (rc == 0 && resp.text_len > 0)
            (void)write_full(out, resp.text, resp.text_len);
        else {
            char err[64];
            int el = snprintf(err, sizeof err, "[erro %d do servico]\n", rc);
            (void)write_full(out, err, (size_t)el);
        }
        close(out);
    }
    return rc;
}
#endif /* GIROTRON_LLM_FAT */

static void usage(void)
{
    fprintf(stderr,
        "girotron_llm — utilitario de inferencia llama2 (GiroTron)\n"
        "uso:\n"
        "  girotron_llm serve <modelo.bin> <tokenizer.bin>   inicia o servico\n"
        "  girotron_llm ask <gravity 0..1> <prompt>          consulta o servico\n"
        "  girotron_llm serve-fat [dev] [modelo]             servico com modelo de uma particao FAT\n"
        "  girotron_llm ask-fat <g> <n> <prompt> [dev]       consulta e grava RESPOSTA.TXT na FAT\n"
        "  girotron_llm daemon [dev] [modelo]                servico em segundo plano (endpoint)\n"
        "  girotron_llm load [dev]                           copia o modelo da FAT para /tmp/girotron-llm\n"
        "  girotron_llm ls <pasta-minix|dev-fat> [subpasta]  gestor de ficheiros (lista)\n"
        "  girotron_llm ask-file <g> <n> <p> <r>             consulta lendo p e gravando r\n"
        "  girotron_llm status                               estado do utilitario\n");
}

int main(int argc, char *argv[])
{
    if (argc < 2) { usage(); return 0; }
    if (strcmp(argv[1], "status") == 0) { printf("girotron_llm: ok\n"); return 0; }
    if (strcmp(argv[1], "serve") == 0) {
        if (argc < 4) { usage(); return 1; }
        return serve(argv[2], argv[3]);
    }
    if (strcmp(argv[1], "ask") == 0) {
        if (argc < 4) { usage(); return 1; }
        return ask((float)atof(argv[2]), argv[3]);
    }
#ifdef GIROTRON_LLM_FAT
    if (strcmp(argv[1], "serve-fat") == 0) {
        return serve_fat(argc >= 3 ? argv[2] : NULL,
                         argc >= 4 ? argv[3] : NULL);
    }
    if (strcmp(argv[1], "ask-fat") == 0) {
        girotron_llm_request_t  req;
        girotron_llm_response_t resp;
        const char *dev;
        int rc, maxtok;
        if (argc < 5) { usage(); return 1; }
        maxtok = atoi(argv[3]);
        dev = argc >= 6 ? argv[5] : NULL;
        memset(&req, 0, sizeof req);
        req.type = GIROTRON_LLM_REQ_GENERATE;
        req.gravity_u16 = gravity_to_u16((float)atof(argv[2]));
        req.max_tokens = (uint16_t)(maxtok > 0 ? maxtok : 32);
        req.prompt_len = (uint16_t)strlen(argv[4]);
        if (req.prompt_len > GIROTRON_LLM_MAX_PROMPT)
            req.prompt_len = GIROTRON_LLM_MAX_PROMPT;
        memcpy(req.prompt, argv[4], req.prompt_len);
        memset(&resp, 0, sizeof resp);
        rc = girotron_llm_query(&req, &resp);
        if (rc != 0) { fprintf(stderr, "girotron_llm: erro %d\n", rc); return rc; }
        printf("%s\n", resp.text);
        (void)fat_write_text(dev, "RESPOSTA.TXT", resp.text, resp.text_len);
        return 0;
    }
    if (strcmp(argv[1], "ls") == 0)
        return fm_ls(argc >= 3 ? argv[2] : NULL,
                     argc >= 4 ? argv[3] : NULL);
    if (strcmp(argv[1], "ask-file") == 0) {
        if (argc < 6) { usage(); return 1; }
        return ask_file(argv[2], argv[3], argv[4], argv[5]);
    }
    if (strcmp(argv[1], "load") == 0)
        return load_model_from_fat(argc >= 3 ? argv[2] : NULL);
    if (strcmp(argv[1], "daemon") == 0) {
        const char *dev = argc >= 3 ? argv[2] : NULL;
        const char *model = argc >= 4 ? argv[3] : NULL;
        int d = daemonize_with("/var/run/girotron-llm.log");
        if (d == 0) {
            printf("girotron_llm: servico em segundo plano (endpoint %s)\n",
                   GIROTRON_LLM_ENDPOINT);
            return 0;
        }
        if (d < 0) { perror("fork"); return 1; }
        return serve_fat(dev, model);   /* filho: fica a servir */
    }
#endif
    usage();
    return 0;
}

