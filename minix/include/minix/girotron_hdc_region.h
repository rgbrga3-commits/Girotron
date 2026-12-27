#ifndef MINIX_GIROTRON_HDC_REGION_H
#define MINIX_GIROTRON_HDC_REGION_H

#include <stdint.h>

#include <minix/girotron_hdc_raw.h>

#define GIROTRON_HDC_REGION_SECTORS (64u * 1024u * 1024u / GIROTRON_RAW_SECTOR)

typedef struct {
    void *context;
    uint64_t disk_sectors;
    uint64_t start_lba;
    uint64_t sectors;
    uint64_t io_sectors;
    int partition_node;
    int (*io_read)(void *context, uint64_t lba, void *buffer, uint32_t count);
    int (*io_write)(void *context, uint64_t lba, const void *buffer,
                    uint32_t count);
    int (*io_flush)(void *context);
} girotron_hdc_region_t;

int girotron_hdc_region_open(girotron_hdc_region_t *region,
                             const uint8_t mbr[GIROTRON_RAW_SECTOR],
                             uint64_t disk_sectors, uint64_t io_sectors,
                             int partition_node, void *context,
                             int (*read)(void *, uint64_t, void *, uint32_t),
                             int (*write)(void *, uint64_t, const void *,
                                          uint32_t),
                             int (*flush)(void *),
                             girotron_raw_dev_t *device);
int girotron_hdc_region_validate_capacity(uint64_t driver_sectors,
                                         uint64_t image_sectors,
                                         uint64_t required_sectors,
                                         uint64_t cylinder_sectors,
                                         uint64_t *difference);
int girotron_hdc_region_read(void *context, uint64_t lba, void *buffer,
                             uint32_t count);
int girotron_hdc_region_write(void *context, uint64_t lba,
                              const void *buffer, uint32_t count);
int girotron_hdc_region_flush(void *context);

#endif
