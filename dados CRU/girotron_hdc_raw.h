/*
 * girotron_hdc_raw - journal persistente do HDC em regiao crua de disco.
 * Sem sistema de arquivos. Independente de USB: o transporte e' um
 * girotron_raw_dev_t (arquivo, /dev/c0d1pX, /dev/usb_diskN, ...).
 * Retorna 0 ou errno (EINVAL, ENOENT, EIO, ENOSPC, EROFS).
 */
#ifndef GIROTRON_HDC_RAW_H
#define GIROTRON_HDC_RAW_H
#include <stdint.h>

#define GIROTRON_RAW_SECTOR       512u
#define GIROTRON_RAW_MAX_PAYLOAD  4096u
#define GIROTRON_RAW_DATA_START   8u     /* setores 0,1 = superblocos A/B */
#define GIROTRON_RAW_MIN_SECTORS  64u

typedef struct {
    void *ctx;
    uint64_t sectors;                     /* tamanho da regiao */
    int (*read)(void *ctx, uint64_t lba, void *buf, uint32_t n);
    int (*write)(void *ctx, uint64_t lba, const void *buf, uint32_t n);
    int (*flush)(void *ctx);
} girotron_raw_dev_t;

typedef struct {
    girotron_raw_dev_t dev;
    uint64_t gen;            /* geracao do superbloco (= epoca dos registros) */
    uint32_t active;         /* metade ativa: 0 ou 1 */
    uint64_t half_sectors;
    uint64_t pos;            /* proximo setor livre na metade ativa */
    uint32_t next_seq;
    uint32_t count;          /* registros validos */
    int read_only;           /* vira 1 apos falha de escrita */
} girotron_raw_t;

typedef int (*girotron_raw_cb)(void *ctx, const void *data, uint32_t len);
typedef int (*girotron_raw_emit)(void *emit_ctx, const void *data, uint32_t len);
typedef int (*girotron_raw_live)(void *ctx, girotron_raw_emit emit, void *emit_ctx);

/* Apaga/cria a regiao. So chamar com autorizacao explicita do usuario. */
int girotron_raw_format(girotron_raw_t *raw, const girotron_raw_dev_t *dev);
/* ENOENT = regiao sem superbloco valido (nao formatada). */
int girotron_raw_open(girotron_raw_t *raw, const girotron_raw_dev_t *dev);
int girotron_raw_replay(girotron_raw_t *raw, girotron_raw_cb cb, void *ctx);
int girotron_raw_append(girotron_raw_t *raw, const void *data, uint32_t len);
/* ENOSPC => chamar compact com a funcao que emite os registros vivos. */
int girotron_raw_compact(girotron_raw_t *raw, girotron_raw_live live, void *ctx);

#endif
