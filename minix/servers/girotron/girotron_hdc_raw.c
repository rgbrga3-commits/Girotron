#include <minix/girotron_hdc_raw.h>
#include <errno.h>
#include <string.h>

#define SB_MAGIC "GIROHDC1"
#define REC_MAGIC 0x43455247u /* "GREC" */
#define REC_HDR 20u

static uint32_t crc32(uint32_t c, const uint8_t *p, size_t n)
{
    c = ~c;
    while (n--) {
        c ^= *p++;
        for (int i = 0; i < 8; i++) c = (c >> 1) ^ (0xEDB88320u & (0u - (c & 1u)));
    }
    return ~c;
}
static void put32(uint8_t *p, uint32_t v) { for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static void put64(uint8_t *p, uint64_t v) { for (int i = 0; i < 8; i++) p[i] = (uint8_t)(v >> (8 * i)); }
static uint32_t get32(const uint8_t *p) { uint32_t v = 0; for (int i = 3; i >= 0; i--) v = (v << 8) | p[i]; return v; }
static uint64_t get64(const uint8_t *p) { uint64_t v = 0; for (int i = 7; i >= 0; i--) v = (v << 8) | p[i]; return v; }

static uint64_t half_base(const girotron_raw_t *r) { return GIROTRON_RAW_DATA_START + (uint64_t)r->active * r->half_sectors; }

static int dev_read(const girotron_raw_t *r, uint64_t lba, void *buf, uint32_t n)
{
    if (lba > r->dev.sectors || n > r->dev.sectors - lba) return EINVAL;
    return r->dev.read(r->dev.ctx, lba, buf, n) == 0 ? 0 : EIO;
}
static int dev_write(girotron_raw_t *r, uint64_t lba, const void *buf, uint32_t n)
{
    if (lba > r->dev.sectors || n > r->dev.sectors - lba) return EINVAL;
    if (r->dev.write(r->dev.ctx, lba, buf, n) != 0) { r->read_only = 1; return EIO; }
    return 0;
}
static int dev_flush(girotron_raw_t *r)
{
    if (r->dev.flush && r->dev.flush(r->dev.ctx) != 0) { r->read_only = 1; return EIO; }
    return 0;
}

static int write_sb(girotron_raw_t *r)
{
    uint8_t s[GIROTRON_RAW_SECTOR];
    memset(s, 0, sizeof(s));
    memcpy(s, SB_MAGIC, 8);
    put32(s + 8, 1);
    put32(s + 12, r->active);
    put64(s + 16, r->gen);
    put64(s + 24, r->half_sectors);
    put64(s + 32, r->dev.sectors);
    put32(s + 40, crc32(0, s, 40));
    int e = dev_write(r, r->gen & 1u, s, 1);   /* alterna A/B pela geracao */
    return e ? e : dev_flush(r);
}

static int read_sb(const girotron_raw_t *r, uint32_t slot, girotron_raw_t *out)
{
    uint8_t s[GIROTRON_RAW_SECTOR];
    if (dev_read(r, slot, s, 1)) return EIO;
    if (memcmp(s, SB_MAGIC, 8) || get32(s + 8) != 1) return ENOENT;
    if (get32(s + 40) != crc32(0, s, 40)) return ENOENT;
    if (get64(s + 32) != r->dev.sectors) return EINVAL;
    out->active = get32(s + 12);
    out->gen = get64(s + 16);
    out->half_sectors = get64(s + 24);
    if (out->active > 1 || out->half_sectors == 0 ||
        GIROTRON_RAW_DATA_START + 2 * out->half_sectors > r->dev.sectors) return EINVAL;
    return 0;
}

/* Percorre registros validos da metade ativa. Para no primeiro invalido
 * (cauda rasgada, registro de epoca antiga ou seq fora de ordem). */
static int scan(girotron_raw_t *r, girotron_raw_cb cb, void *ctx)
{
    uint8_t first[GIROTRON_RAW_SECTOR];
    uint8_t big[GIROTRON_RAW_MAX_PAYLOAD + GIROTRON_RAW_SECTOR];
    uint64_t pos = 0;
    uint32_t seq = 1, count = 0;

    while (pos < r->half_sectors) {
        if (dev_read(r, half_base(r) + pos, first, 1)) return EIO;
        if (get32(first) != REC_MAGIC || get32(first + 4) != (uint32_t)r->gen ||
            get32(first + 8) != seq) break;
        uint32_t len = get32(first + 12);
        if (len == 0 || len > GIROTRON_RAW_MAX_PAYLOAD) break;
        uint32_t need = (REC_HDR + len + GIROTRON_RAW_SECTOR - 1) / GIROTRON_RAW_SECTOR;
        if (pos + need > r->half_sectors) break;
        if (dev_read(r, half_base(r) + pos, big, need)) return EIO;
        uint32_t want = get32(big + 16);
        memset(big + 16, 0, 4);
        if (crc32(0, big, REC_HDR + len) != want) break;
        if (cb) {
            int result = cb(ctx, big + REC_HDR, len);
            if (result != 0) return result;
        }
        pos += need; seq++; count++;
    }
    r->pos = pos; r->next_seq = seq; r->count = count;
    return 0;
}

int girotron_raw_format(girotron_raw_t *r, const girotron_raw_dev_t *dev)
{
    girotron_raw_dev_t device;
    uint8_t z[GIROTRON_RAW_SECTOR];
    if (!r || !dev || !dev->read || !dev->write ||
        dev->sectors < GIROTRON_RAW_MIN_SECTORS) return EINVAL;
    device = *dev;
    memset(r, 0, sizeof(*r));
    r->dev = device;
    r->half_sectors = (device.sectors - GIROTRON_RAW_DATA_START) / 2;
    r->gen = 1; r->active = 0; r->next_seq = 1;
    memset(z, 0, sizeof(z));
    int e;
    if ((e = dev_write(r, 0, z, 1))) return e;
    if ((e = dev_write(r, 1, z, 1))) return e;
    if ((e = dev_write(r, half_base(r), z, 1))) return e;
    return write_sb(r);
}

int girotron_raw_open(girotron_raw_t *r, const girotron_raw_dev_t *dev)
{
    girotron_raw_t a, b;
    if (!r || !dev || !dev->read ||
        dev->sectors < GIROTRON_RAW_MIN_SECTORS) return EINVAL;
    memset(r, 0, sizeof(*r)); r->dev = *dev;
    memset(&a, 0, sizeof(a)); memset(&b, 0, sizeof(b));
    int ea = read_sb(r, 0, &a), eb = read_sb(r, 1, &b);
    if (ea == EIO || eb == EIO) return EIO;
    if (ea == EINVAL || eb == EINVAL) return EINVAL;
    if (ea && eb) return ENOENT;
    const girotron_raw_t *pick = (!ea && (eb || a.gen > b.gen)) ? &a : &b;
    r->gen = pick->gen; r->active = pick->active; r->half_sectors = pick->half_sectors;
    return scan(r, NULL, NULL);
}

int girotron_raw_replay(girotron_raw_t *r, girotron_raw_cb cb, void *ctx)
{
    if (!r) return EINVAL;
    girotron_raw_t copy = *r;
    int e = scan(&copy, cb, ctx);
    return e;
}

int girotron_raw_append(girotron_raw_t *r, const void *data, uint32_t len)
{
    uint8_t buf[GIROTRON_RAW_MAX_PAYLOAD + GIROTRON_RAW_SECTOR];
    if (!r) return EINVAL;
    if (r->read_only) return EROFS;
    if (!data || len == 0 || len > GIROTRON_RAW_MAX_PAYLOAD) return EINVAL;
    uint32_t need = (REC_HDR + len + GIROTRON_RAW_SECTOR - 1) / GIROTRON_RAW_SECTOR;
    if (r->pos + need > r->half_sectors) return ENOSPC;
    memset(buf, 0, (size_t)need * GIROTRON_RAW_SECTOR);
    put32(buf, REC_MAGIC); put32(buf + 4, (uint32_t)r->gen);
    put32(buf + 8, r->next_seq); put32(buf + 12, len);
    memcpy(buf + REC_HDR, data, len);
    put32(buf + 16, crc32(0, buf, REC_HDR + len));
    int e = dev_write(r, half_base(r) + r->pos, buf, need);
    if (!e) e = dev_flush(r);
    if (e) return e;
    r->pos += need; r->next_seq++; r->count++;
    return 0;
}

static int emit_cb(void *c, const void *d, uint32_t n) { return girotron_raw_append((girotron_raw_t *)c, d, n); }

int girotron_raw_compact(girotron_raw_t *r, girotron_raw_live live, void *ctx)
{
    if (!r || !live) return EINVAL;
    girotron_raw_t t = *r;
    if (r->read_only) return EROFS;
    t.gen = r->gen + 1; t.active = 1u - r->active;
    t.pos = 0; t.next_seq = 1; t.count = 0;
    uint8_t z[GIROTRON_RAW_SECTOR]; memset(z, 0, sizeof(z));
    int e = dev_write(&t, half_base(&t), z, 1);      /* limpa inicio da metade nova */
    if (!e) e = live(ctx, emit_cb, &t);
    if (!e) e = dev_flush(&t);
    if (!e) e = write_sb(&t);   /* commit: so agora a metade nova vira a ativa */
    if (e) { if (t.read_only) r->read_only = 1; return e; }
    *r = t;
    return 0;
}
