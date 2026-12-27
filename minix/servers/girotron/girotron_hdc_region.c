#include <minix/girotron_hdc_region.h>

#include <errno.h>
#include <string.h>

#define MBR_PARTITION_TABLE_OFFSET 446
#define MBR_PARTITION_ENTRY_SIZE 16
#define MBR_PARTITION_COUNT 4
#define MBR_PARTITION_TYPE_HDC 0xDA
#define MBR_MIN_PARTITION_LBA 2048

static uint32_t read_le32(const uint8_t *bytes)
{
    return (uint32_t)bytes[0] |
        ((uint32_t)bytes[1] << 8) |
        ((uint32_t)bytes[2] << 16) |
        ((uint32_t)bytes[3] << 24);
}

static int find_hdc_partition(const uint8_t mbr[GIROTRON_RAW_SECTOR],
                              uint64_t disk_sectors, uint64_t *start_lba,
                              uint64_t *sectors)
{
    unsigned int hdc_count = 0;
    unsigned int hdc_index = 0;
    uint64_t hdc_start = 0;
    uint64_t hdc_size = 0;
    unsigned int i;

    if (mbr[510] != 0x55 || mbr[511] != 0xAA) {
        return EINVAL;
    }
    for (i = 0; i < MBR_PARTITION_COUNT; i++) {
        const uint8_t *entry = mbr + MBR_PARTITION_TABLE_OFFSET +
            i * MBR_PARTITION_ENTRY_SIZE;
        uint32_t part_start = read_le32(entry + 8);
        uint32_t part_size = read_le32(entry + 12);

        if (entry[4] == 0 || part_size == 0) {
            continue;
        }
        if ((uint64_t)part_start > disk_sectors ||
            (uint64_t)part_size > disk_sectors - part_start) {
            return EINVAL;
        }
        if (entry[4] == MBR_PARTITION_TYPE_HDC) {
            hdc_count++;
            hdc_index = i;
            hdc_start = part_start;
            hdc_size = part_size;
        }
    }
    if (hdc_count != 1) {
        return hdc_count == 0 ? ENOENT : EINVAL;
    }
    if (hdc_start < MBR_MIN_PARTITION_LBA ||
        hdc_size != GIROTRON_HDC_REGION_SECTORS) {
        return EINVAL;
    }
    for (i = 0; i < MBR_PARTITION_COUNT; i++) {
        const uint8_t *entry = mbr + MBR_PARTITION_TABLE_OFFSET +
            i * MBR_PARTITION_ENTRY_SIZE;
        uint64_t part_start;
        uint64_t part_end;
        uint64_t hdc_end = hdc_start + hdc_size;
        uint32_t part_size;

        if (i == hdc_index || entry[4] == 0) {
            continue;
        }
        part_start = read_le32(entry + 8);
        part_size = read_le32(entry + 12);
        if (part_size == 0) {
            continue;
        }
        part_end = part_start + part_size;
        if (part_start < hdc_end && hdc_start < part_end) {
            return EINVAL;
        }
    }
    *start_lba = hdc_start;
    *sectors = hdc_size;
    return 0;
}

int girotron_hdc_region_open(girotron_hdc_region_t *region,
                             const uint8_t mbr[GIROTRON_RAW_SECTOR],
                             uint64_t disk_sectors, uint64_t io_sectors,
                             int partition_node, void *context,
                             int (*read)(void *, uint64_t, void *, uint32_t),
                             int (*write)(void *, uint64_t, const void *,
                                          uint32_t),
                             int (*flush)(void *),
                             girotron_raw_dev_t *device)
{
    uint64_t start_lba;
    uint64_t sectors;
    int result;

    if (region == NULL || mbr == NULL || disk_sectors == 0 ||
        context == NULL || read == NULL || write == NULL || device == NULL) {
        return EINVAL;
    }
    result = find_hdc_partition(mbr, disk_sectors, &start_lba, &sectors);
    if (result != 0) {
        return result;
    }
    if (io_sectors != (partition_node ? sectors : disk_sectors)) {
        return EINVAL;
    }
    memset(region, 0, sizeof(*region));
    region->context = context;
    region->disk_sectors = disk_sectors;
    region->start_lba = start_lba;
    region->sectors = sectors;
    region->io_sectors = io_sectors;
    region->partition_node = partition_node;
    region->io_read = read;
    region->io_write = write;
    region->io_flush = flush;
    device->ctx = region;
    device->sectors = sectors;
    device->read = girotron_hdc_region_read;
    device->write = girotron_hdc_region_write;
    device->flush = flush != NULL ? girotron_hdc_region_flush : NULL;
    return 0;
}

int girotron_hdc_region_validate_capacity(uint64_t driver_sectors,
                                         uint64_t image_sectors,
                                         uint64_t required_sectors,
                                         uint64_t cylinder_sectors,
                                         uint64_t *difference)
{
    uint64_t delta;

    if (image_sectors == 0 || cylinder_sectors == 0 || difference == NULL ||
        required_sectors > image_sectors ||
        required_sectors > driver_sectors) {
        return EINVAL;
    }
    delta = driver_sectors > image_sectors ?
        driver_sectors - image_sectors : image_sectors - driver_sectors;
    if (delta >= cylinder_sectors) {
        return EINVAL;
    }
    *difference = delta;
    return 0;
}

static int region_lba(girotron_hdc_region_t *region, uint64_t lba,
                      uint32_t count, uint64_t *io_lba)
{
    uint64_t base;

    if (count > region->sectors ||
        lba > region->sectors - count) {
        return EINVAL;
    }
    base = region->partition_node ? 0 : region->start_lba;
    if (base > region->io_sectors ||
        count > region->io_sectors - base ||
        lba > region->io_sectors - base - count) {
        return EINVAL;
    }
    *io_lba = base + lba;
    return 0;
}

int girotron_hdc_region_read(void *context, uint64_t lba, void *buffer,
                             uint32_t count)
{
    girotron_hdc_region_t *region = context;
    uint64_t io_lba;
    int result;

    if (region == NULL || buffer == NULL || count == 0) {
        return EINVAL;
    }
    result = region_lba(region, lba, count, &io_lba);
    return result != 0 ? result :
        region->io_read(region->context, io_lba, buffer, count);
}

int girotron_hdc_region_write(void *context, uint64_t lba,
                              const void *buffer, uint32_t count)
{
    girotron_hdc_region_t *region = context;
    uint64_t io_lba;
    int result;

    if (region == NULL || buffer == NULL || count == 0) {
        return EINVAL;
    }
    result = region_lba(region, lba, count, &io_lba);
    return result != 0 ? result :
        region->io_write(region->context, io_lba, buffer, count);
}

int girotron_hdc_region_flush(void *context)
{
    girotron_hdc_region_t *region = context;

    if (region == NULL || region->io_flush == NULL) {
        return EINVAL;
    }
    return region->io_flush(region->context);
}
