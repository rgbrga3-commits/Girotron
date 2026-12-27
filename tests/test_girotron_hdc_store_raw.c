#define _POSIX_C_SOURCE 200809L

#include <minix/girotron_hdc.h>

#ifdef NDEBUG
#undef NDEBUG
#endif
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define TEST_SECTORS 4096

typedef struct {
    unsigned char *bytes;
} test_disk_t;

static int test_read(void *context, uint64_t lba, void *buffer, uint32_t count)
{
    test_disk_t *disk = context;

    if (lba > TEST_SECTORS || count > TEST_SECTORS - lba) {
        return -1;
    }
    memcpy(buffer, disk->bytes + lba * GIROTRON_RAW_SECTOR,
           (size_t)count * GIROTRON_RAW_SECTOR);
    return 0;
}

static int test_write(void *context, uint64_t lba, const void *buffer,
                      uint32_t count)
{
    test_disk_t *disk = context;

    if (lba > TEST_SECTORS || count > TEST_SECTORS - lba) {
        return -1;
    }
    memcpy(disk->bytes + lba * GIROTRON_RAW_SECTOR, buffer,
           (size_t)count * GIROTRON_RAW_SECTOR);
    return 0;
}

static int test_flush(void *context)
{
    (void)context;
    return 0;
}

int main(void)
{
    test_disk_t disk;
    girotron_raw_dev_t device;
    girotron_hdc_store_t store;
    char output[GIROTRON_HDC_MAX_TEXT + 1];
    int similarity;

    disk.bytes = calloc(TEST_SECTORS, GIROTRON_RAW_SECTOR);
    assert(disk.bytes != NULL);
    device.ctx = &disk;
    device.sectors = TEST_SECTORS;
    device.read = test_read;
    device.write = test_write;
    device.flush = test_flush;

    assert(girotron_hdc_store_init_raw(&store, &device) == 0);
    assert(store.raw_enabled && !store.raw_formatted && store.count == 0);
    assert(girotron_hdc_store_learn(&store, "not formatted", 13) == ENODEV);
    assert(girotron_hdc_store_format_raw(&store) == 0);
    assert(store.raw_formatted && store.count == 0);
    assert(girotron_hdc_store_learn(&store, "persistent HDC record", 21) == 0);
    store.raw.pos = store.raw.half_sectors;
    assert(girotron_hdc_store_learn(&store, "record after compaction", 23) ==
           0);
    assert(store.raw.active == 1 && store.count == 2);
    girotron_hdc_store_destroy(&store);

    assert(girotron_hdc_store_init_raw(&store, &device) == 0);
    assert(store.raw_formatted && store.count == 2);
    assert(girotron_hdc_store_recall(&store, "persistent HDC record", 21,
                                     output, sizeof(output),
                                     &similarity) == 0);
    assert(strcmp(output, "persistent HDC record") == 0);
    assert(similarity == 100);
    assert(girotron_hdc_store_recall(&store, "record after compaction", 23,
                                     output, sizeof(output),
                                     &similarity) == 0);
    assert(strcmp(output, "record after compaction") == 0);
    girotron_hdc_store_destroy(&store);
    free(disk.bytes);

    puts("girotron_hdc_store_raw: ok");
    return 0;
}
