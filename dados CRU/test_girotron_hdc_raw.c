#include "girotron_hdc_raw.h"
#undef NDEBUG
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint8_t *mem; int fail_writes; } mem_t;
static int mrd(void *c, uint64_t l, void *b, uint32_t n){ memcpy(b,((mem_t*)c)->mem+l*512,(size_t)n*512); return 0; }
static int mwr(void *c, uint64_t l, const void *b, uint32_t n){ mem_t*m=c; if(m->fail_writes) return -1; memcpy(m->mem+l*512,b,(size_t)n*512); return 0; }
static int mfl(void *c){ (void)c; return 0; }

static int n_seen; static char last[64];
static int count_cb(void *c,const void*d,uint32_t n){ (void)c; n_seen++; memcpy(last,d,n); last[n]=0; return 0; }
static int live_cb(void *c, girotron_raw_emit emit, void *ec){ (void)c; return emit(ec,"vivo-1",6) || emit(ec,"vivo-2",6); }

int main(void)
{
    const uint32_t S = 64;
    mem_t m = { calloc(S, 512), 0 };
    girotron_raw_dev_t dev = { &m, S, mrd, mwr, mfl };
    girotron_raw_t r, r2;

    assert(girotron_raw_open(&r, &dev) == ENOENT);          /* nao formatada */
    assert(girotron_raw_format(&r, &dev) == 0);
    assert(girotron_raw_append(&r, "", 0) == EINVAL);
    assert(girotron_raw_append(&r, "MINIX service IPC", 17) == 0);
    assert(girotron_raw_append(&r, "fault recovery", 14) == 0);

    assert(girotron_raw_open(&r2, &dev) == 0 && r2.count == 2);   /* persistiu */
    n_seen = 0; assert(girotron_raw_replay(&r2, count_cb, NULL) == 0);
    assert(n_seen == 2 && strcmp(last, "fault recovery") == 0);

    /* cauda rasgada: lixo apos o ultimo registro e' ignorado e sobrescrito */
    memset(m.mem + (GIROTRON_RAW_DATA_START + r2.pos) * 512, 0xAB, 300);
    assert(girotron_raw_open(&r2, &dev) == 0 && r2.count == 2);
    assert(girotron_raw_append(&r2, "terceiro", 8) == 0);
    assert(girotron_raw_open(&r2, &dev) == 0 && r2.count == 3);

    /* registro corrompido no meio: replay so ate o ultimo valido */
    m.mem[(GIROTRON_RAW_DATA_START + 1) * 512 + 25] ^= 0xFF;
    assert(girotron_raw_open(&r2, &dev) == 0 && r2.count == 1);
    m.mem[(GIROTRON_RAW_DATA_START + 1) * 512 + 25] ^= 0xFF;

    /* encher -> ENOSPC -> compactar -> continua */
    int e = 0, i = 0;
    while ((e = girotron_raw_append(&r2, "x", 1)) == 0) i++;
    assert(e == ENOSPC && i > 5);
    assert(girotron_raw_compact(&r2, live_cb, NULL) == 0);
    assert(r2.count == 2 && r2.active == 1);
    assert(girotron_raw_append(&r2, "pos-compact", 11) == 0);
    assert(girotron_raw_open(&r, &dev) == 0 && r.count == 3 && r.active == 1);

    /* queda de energia no meio da compactacao: superbloco nao foi trocado */
    girotron_raw_t before = r;
    m.fail_writes = 0;
    assert(girotron_raw_compact(&r, live_cb, NULL) == 0);   /* completa */
    /* simula crash: refaz o superbloco antigo (slot par/impar da geracao nova) */
    memset(m.mem + (r.gen & 1) * 512, 0, 512);
    assert(girotron_raw_open(&r2, &dev) == 0);
    assert(r2.gen == before.gen && r2.count == before.count);   /* volta ao estado anterior */

    /* falha de escrita: vira somente-leitura, leitura segue valida */
    m.fail_writes = 1;
    assert(girotron_raw_append(&r2, "falha", 5) == EIO);
    assert(r2.read_only && girotron_raw_append(&r2, "falha", 5) == EROFS);
    m.fail_writes = 0;
    assert(girotron_raw_open(&r, &dev) == 0 && r.count == before.count);

    puts("girotron_hdc_raw: ok");
    return 0;
}
