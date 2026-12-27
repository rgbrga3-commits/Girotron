#ifndef GIROTRON_HDC_RAW_DEVICE_H
#define GIROTRON_HDC_RAW_DEVICE_H

#include <minix/girotron_hdc_region.h>

typedef struct {
    int fd;
    int partition_node;
    uint64_t disk_sectors;
    uint64_t cylinder_sectors;
    girotron_hdc_region_t region;
    girotron_raw_dev_t device;
} girotron_hdc_raw_device_t;

int girotron_hdc_raw_device_open(const char *disk_path,
                                 girotron_hdc_raw_device_t *backend);
int girotron_hdc_raw_device_open_diagnostic(
    const char *disk_path, girotron_hdc_raw_device_t *backend,
    const char **failure_stage);
int girotron_hdc_raw_device_open_partition0_only_diagnostic(
    const char *disk_path, girotron_hdc_raw_device_t *backend,
    const char **failure_stage);
void girotron_hdc_raw_device_close(girotron_hdc_raw_device_t *backend);

#endif
